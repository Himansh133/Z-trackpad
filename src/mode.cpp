#include "mode.hpp"
#include "device.hpp"
#include "session.hpp"

#include <iostream>
#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>

using namespace std;
using namespace chrono;

bool SpecialMode::try_enter_special(const InputState& state) {
    if (held || !state.activated || !state.supervised || !state.active_session ||
        state.contacts || state.buttons) return false;
    held = set_grab(true);
    return held;
}

void SpecialMode::release() {
    if (held) set_grab(false);
    held = false;
}

bool SpecialMode::check(bool session_active, bool healthy, bool cancelled) {
    if (!session_active || !healthy || cancelled) release();
    return held;
}

namespace {
// Check kernel state on both sides of the grab. Reject pending input too.
bool clean_boundary(const TouchpadReader& reader) {
    array<int, 65> slots{};
    slots[0] = ABS_MT_TRACKING_ID;
    int count = libevdev_get_num_slots(reader.raw);
    if (ioctl(reader.fd, EVIOCGMTSLOTS((count + 1) * sizeof(int)), slots.data()) < 0)
        return false;
    for (int i = 1; i <= count; ++i)
        if (slots[i] >= 0) return false;
    array<unsigned char, (KEY_CNT + 7) / 8> keys{};
    if (ioctl(reader.fd, EVIOCGKEY(keys.size()), keys.data()) < 0) return false;
    for (auto byte : keys) if (byte) return false;
    pollfd input{reader.fd, POLLIN, 0};
    return poll(&input, 1, 0) == 0;
}

int trial(const Touchpad& pad, int heartbeat, const FrameHandler& handler) {
    Session session;
    TouchpadReader reader(pad);
    SpecialMode mode([&](bool acquire) {
        return libevdev_grab(reader.raw, acquire ? LIBEVDEV_GRAB : LIBEVDEV_UNGRAB) == 0;
    });
    if (!clean_boundary(reader) ||
        !mode.try_enter_special({true, report_progress(heartbeat), session.active(), false, false}) ||
        !clean_boundary(reader)) return 1;

    InputSafety safety;
    auto end = steady_clock::now() + (handler ? 5s : 2s);
    pollfd fds[] = {{session.fd(), POLLIN, 0}, {reader.fd, POLLIN, 0}};
    while (steady_clock::now() < end) {
        int rc = poll(fds, 2, 50);
        if (!mode.check(rc >= 0 && !(fds[0].revents & ~POLLIN) && session.active(),
                        !(fds[1].revents & ~POLLIN) && report_progress(heartbeat), false))
            return 1;
        if (!(fds[1].revents & POLLIN)) continue;
        Frame frame;
        for (;;) {
            auto result = reader.read_frame(frame);
            if (result == FrameResult::Pending) break;
            timespec now{};
            if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 1;
            auto age = microseconds(now.tv_sec * 1000000LL + now.tv_nsec / 1000 - frame.time_us);
            if (safety.should_stop(result, age) || !session.active()) return 1;
            if (steady_clock::now() >= end) break;
            if (handler && handler(frame, reader.raw)) {
                mode.release();
                return 0;
            }
        }
    }
    mode.release();
    return 0;
}
}

OwnerExit supervised_trial(const Touchpad& pad, const FrameHandler& handler) {
    return supervise_owner([&](int heartbeat) {
        try { return trial(pad, heartbeat, handler); }
        catch (const exception&) { return 1; }
    });
}

int handoff(string_view id) {
    if (id.empty() || geteuid() == 0) throw runtime_error("Requires a touchpad ID and desktop user.");
    auto pad = select_touchpad(discover_touchpads(), id);
    cout << "Testing native handoff for two seconds on " << pad.name << endl;
    auto result = supervised_trial(pad, {});
    if (result != OwnerExit::Completed)
        throw runtime_error("Handoff cancelled. Check permissions, session and lifted contacts.");
    cout << "Trial ended. Verify native pointer, clicks and scrolling.\n";
    return 0;
}
