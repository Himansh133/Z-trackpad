#include "safety.hpp"
#include <cassert>
#include <csignal>
#include <iostream>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace std;
using namespace chrono;

int main() {
    constexpr auto late = 25001us;
    InputSafety safety;
    assert(!safety.should_stop(FrameResult::Ready, late));
    assert(!safety.should_stop(FrameResult::Ready, late));
    assert(!safety.should_stop(FrameResult::Ready, 25ms));
    assert(!safety.should_stop(FrameResult::Ready, late));
    assert(!safety.should_stop(FrameResult::Pending, 5s));
    assert(!safety.should_stop(FrameResult::Ready, late));
    assert(safety.should_stop(FrameResult::Ready, late));
    assert(safety.should_stop(FrameResult::Ready, 1ms));
    InputSafety fresh;
    assert(!fresh.should_stop(FrameResult::Ready, 1ms));
    assert(fresh.should_stop(FrameResult::Lost, 0us));
    cout << "Late frames and input loss stop processing until restart." << endl;

    // An idle owner must respond even with no contact events.
    assert(supervise_owner([](int fd) {
        for (int i = 0; i < 8; ++i) {
            poll(nullptr, 0, 50);
            if (!report_progress(fd)) return 1;
        }
        return 0;
    }) == OwnerExit::Completed);
    assert(supervise_owner([](int) { return 1; }) == OwnerExit::Failed);
    cout << "Responsive idle owner and failed owner handled." << endl;

    // A broken heartbeat channel must not bypass the watchdog.
    assert(supervise_owner([](int fd) {
        close(fd);
        poll(nullptr, 0, 500);
        return 0;
    }) != OwnerExit::Completed);

    auto start = steady_clock::now();
    auto result = supervise_owner([](int fd) {
        if (!report_progress(fd)) return 1;
        raise(SIGSTOP);
        return 0;
    });
    auto elapsed = duration_cast<milliseconds>(steady_clock::now() - start);
    assert(result == OwnerExit::TimedOut);
    assert(elapsed >= 250ms && elapsed < 2s);
    assert(waitpid(-1, nullptr, WNOHANG) == -1 && errno == ECHILD);
    cout << "Stalled test owner terminated after " << elapsed.count() << " ms. No restart.\n";
}
