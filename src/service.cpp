#include "service.hpp"

#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

using namespace std;

namespace {
constexpr char socket_name[] = "trackpad.sock";

int fail(const char* operation) {
    perror(operation);
    return 1;
}

bool set_timeout(int fd) {
    timeval timeout{1, 0};
    return setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0
        && setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) == 0;
}

// Only the detached child retains the lock and listener after startup.
int serve(int listener, int lock_fd) {
    if (setsid() < 0) return 1;
    int null_fd = open("/dev/null", O_RDWR);
    if (null_fd < 0) return 1;
    for (int fd = 0; fd < 3; ++fd)
        if (dup2(null_fd, fd) < 0) return 1;
    close(null_fd);

    for (;;) {
        int client = accept4(listener, nullptr, nullptr, SOCK_CLOEXEC);
        if (client < 0) {
            if (errno == EINTR) continue;
            return 1;
        }
        char request;
        if (set_timeout(client) && recv(client, &request, 1, 0) == 1) {
            if (request == 'Q') {
                unlink(socket_name);
                close(listener);
                close(lock_fd);
                send(client, "OK", 2, MSG_NOSIGNAL);
                close(client);
                return 0;
            }
            if (request == 'S') {
                string pid = to_string(getpid());
                send(client, pid.data(), pid.size(), MSG_NOSIGNAL);
            }
        }
        close(client);
    }
}

constexpr int acquired_lock = -1;

int query(const sockaddr_un& address, Command command, int waiting_lock = -1) {
    int client = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (client < 0 || !set_timeout(client)) return fail("Control socket");
    // Another launcher can hold the lock just before it starts listening.
    for (int attempt = 0; connect(client, reinterpret_cast<const sockaddr*>(&address),
                                 sizeof(address)) < 0; ++attempt) {
        if (attempt >= 99 || (errno != ENOENT && errno != ECONNREFUSED))
            return fail("Connect to trackpad");
        // A status check or failed launcher may have dropped the lock without listening.
        if (waiting_lock >= 0 && flock(waiting_lock, LOCK_EX | LOCK_NB) == 0) {
            close(client);
            return acquired_lock;
        }
        usleep(10000);
    }
    bool stop = command == Command::Stop;
    char reply[32]{};
    if (send(client, stop ? "Q" : "S", 1, MSG_NOSIGNAL) != 1 ||
        recv(client, reply, sizeof(reply) - 1, 0) <= 0) {
        cerr << "Trackpad did not respond.\n";
        return 1;
    }
    if (stop) {
        cout << "Stopped\n";
    } else {
        const char* state = waiting_lock < 0 ? "Started" :
            command == Command::Start ? "Already running" : "Running";
        cout << state << " (PID " << reply << ") - controls disabled\n";
    }
    return 0;
}
}

int run_service(Command command) {
    const char* dir = getenv("XDG_RUNTIME_DIR");
    struct stat info{};
    if (!dir || *dir != '/' || chdir(dir) || stat(".", &info) ||
        info.st_uid != getuid() || (info.st_mode & 0777) != 0700) {
        cerr << "Set XDG_RUNTIME_DIR to a private directory owned by your user (0700).\n";
        return 1;
    }
    umask(0077);
    if (command == Command::Start) {
        // Drop inherited pipes and reserve standard descriptors before opening the lock.
        if (close_range(3, UINT_MAX, 0) < 0) return fail("Close inherited files");
        for (int fd = 0; fd < 3; ++fd) {
            if (fcntl(fd, F_GETFD) < 0 && open("/dev/null", O_RDWR) < 0)
                return fail("Reserve standard descriptors");
        }
    }
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, socket_name);
    int lock_fd = open("trackpad.lock", O_CREAT | O_RDWR | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (lock_fd < 0) return fail("Open lock");
    if (flock(lock_fd, LOCK_EX | LOCK_NB) < 0) {
        if (errno != EWOULDBLOCK) return fail("Lock");
        int result = query(address, command, lock_fd);
        if (result != acquired_lock) return result;
    }
    if (command != Command::Start) {
        cout << "Stopped\n";
        return command == Command::Status ? 3 : 0;
    }

    // A killed owner may leave a stale socket behind.
    if (lstat(socket_name, &info) == 0) {
        if (!S_ISSOCK(info.st_mode)) {
            cerr << "Refusing to replace a non-socket file.\n";
            return 1;
        }
        if (unlink(socket_name)) return fail("Remove stale socket");
    }
    int listener = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (listener < 0 || bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address))
        || listen(listener, 16)) return fail("Listen");
    pid_t child = fork();
    if (child < 0) return fail("Start service");
    if (child == 0) _exit(serve(listener, lock_fd));
    close(listener);
    close(lock_fd);
    return query(address, command);
}
