#include "safety.hpp"
#include <cerrno>
#include <csignal>
#include <poll.h>
#include <sys/prctl.h>
extern "C" {
#include <sys/pidfd.h>
}
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace std;
using namespace chrono;

bool InputSafety::should_stop(FrameResult result, microseconds age) {
    if (stopped) return true;
    if (result == FrameResult::Lost) stopped = true;
    if (result == FrameResult::Ready) {
        late = age > 25ms ? late + 1 : 0;
        stopped = late >= 3;
    }
    return stopped;
}

// Call from the owner loop itself, including on idle poll timeouts.
bool report_progress(int fd) {
    auto now = steady_clock::now();
    return send(fd, &now, sizeof(now), MSG_NOSIGNAL | MSG_DONTWAIT) == sizeof(now);
}

namespace {
constexpr auto timeout = 250ms;

OwnerExit monitor(int fd, int process) {
    pollfd channel{fd, POLLIN, 0};
    auto deadline = steady_clock::now() + timeout;
    for (;;) {
        auto left = ceil<milliseconds>(deadline - steady_clock::now());
        if (left <= 0ms) return OwnerExit::TimedOut;
        int ready = poll(&channel, 1, static_cast<int>(left.count()));
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0) return OwnerExit::Failed;
        if (!ready) return OwnerExit::TimedOut;
        if (channel.fd == process)
            return channel.revents & POLLIN ? OwnerExit::Completed : OwnerExit::Failed;
        steady_clock::time_point progress;
        auto bytes = recv(fd, &progress, sizeof(progress), MSG_DONTWAIT);
        if (bytes < 0 && errno == EINTR) continue;
        if (bytes == 0) {
            // A closed socket alone does not prove the owner released its devices.
            channel.fd = process;
            continue;
        }
        if (bytes != sizeof(progress)) return OwnerExit::Failed;
        // Queued heartbeats must not extend the deadline past their actual send time.
        if (progress > deadline) return OwnerExit::TimedOut;
        deadline = progress + timeout;
    }
}
}

OwnerExit supervise_owner(OwnerLoop run) {
    int channel[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, channel) != 0)
        return OwnerExit::Failed;
    pid_t supervisor = getpid();
    pid_t child = fork();
    if (child == 0) {
        close(channel[0]);
        // The owner must only acquire device handles after this guard is armed.
        if (prctl(PR_SET_PDEATHSIG, SIGKILL) != 0 || getppid() != supervisor) _exit(1);
        char start;
        if (recv(channel[1], &start, 1, 0) != 1) _exit(1);
        _exit(run(channel[1]) == 0 ? 0 : 1);
    }
    close(channel[1]);
    if (child < 0) {
        close(channel[0]);
        return OwnerExit::Failed;
    }
    int process = pidfd_open(child, 0);
    OwnerExit result = OwnerExit::Failed;
    if (process >= 0 && send(channel[0], "S", 1, MSG_NOSIGNAL) == 1)
        result = monitor(channel[0], process);
    close(channel[0]);
    if (process >= 0) {
        if (result != OwnerExit::Completed) pidfd_send_signal(process, SIGKILL, nullptr, 0);
        close(process);
    }
    int status{};
    while (waitpid(child, &status, 0) < 0)
        if (errno != EINTR) return OwnerExit::Failed;
    if (result == OwnerExit::Completed && (!WIFEXITED(status) || WEXITSTATUS(status) != 0))
        return OwnerExit::Failed;
    return result;
}
