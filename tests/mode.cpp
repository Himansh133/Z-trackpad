#include "mode.hpp"
#include <cassert>
#include <csignal>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#include <iostream>

using namespace std;

int main() {
    bool held = false;
    int releases = 0;
    InputState clean{true, true, true, false, false};
    SpecialMode mode([&](bool grab) {
        assert(held != grab);
        held = grab;
        if (!grab) ++releases;
        return true;
    });
    for (int i = 0; i < 5; ++i) {
        auto state = clean;
        bool* flags[] = {&state.activated, &state.supervised, &state.active_session,
                         &state.contacts, &state.buttons};
        *flags[i] = !*flags[i];
        assert(!mode.try_enter_special(state) && !held);
    }
    SpecialMode denied([](bool) { return false; });
    assert(!denied.try_enter_special(clean));
    for (int fault = 0; fault < 3; ++fault) {
        assert(mode.try_enter_special(clean) && held);
        assert(!mode.try_enter_special(clean));
        assert(mode.check(true, true, false));
        assert(!mode.check(fault != 0, fault != 1, fault == 2));
        mode.release();
        assert(!held && releases == fault + 1);
    }
    // A kernel file lock models exclusive ownership across child death.
    char path[] = "/tmp/trackpad-mode-XXXXXX";
    int probe = mkstemp(path);
    assert(probe >= 0);
    for (int signal : {SIGKILL, SIGSTOP}) {
        auto result = supervise_owner([&](int heartbeat) {
            close(probe);
            int fd = open(path, O_RDONLY | O_CLOEXEC);
            SpecialMode owner([&](bool grab) {
                return flock(fd, grab ? LOCK_EX | LOCK_NB : LOCK_UN) == 0;
            });
            if (!owner.try_enter_special(clean) || !report_progress(heartbeat)) return 1;
            raise(signal);
            return 0;
        });
        assert(result == (signal == SIGSTOP ? OwnerExit::TimedOut : OwnerExit::Failed));
        assert(flock(probe, LOCK_EX | LOCK_NB) == 0);
        assert(flock(probe, LOCK_UN) == 0);
    }
    close(probe);
    unlink(path);
    cout << "Simulated cancellation, session loss, overload, crash and hang released ownership.\n";
}
