#include "safety.hpp"
#include <ctime>
#include "observer.hpp"
#include "device.hpp"
#include "session.hpp"

#include <fcntl.h>
#include <iostream>
#include <poll.h>
#include <stdexcept>
#include <unistd.h>

using namespace std;

FrameResult capture_frame(libevdev* device, const input_event& event, Frame& frame) {
    if (event.type != EV_SYN) return FrameResult::Pending;
    if (event.code == SYN_DROPPED) {
        frame = {};
        return FrameResult::Lost;
    }
    if (event.code != SYN_REPORT) return FrameResult::Pending;

    // libevdev preserves coordinates for slots omitted from this report.
    int slots = libevdev_get_num_slots(device);
    frame = {};
    if (slots <= 0 || slots > static_cast<int>(frame.contacts.size())) return FrameResult::Lost;
    for (int i = 0; i < slots; ++i) {
        int id = libevdev_get_slot_value(device, i, ABS_MT_TRACKING_ID);
        if (id < 0) continue;
        if (libevdev_has_event_code(device, EV_ABS, ABS_MT_TOOL_TYPE) &&
            libevdev_get_slot_value(device, i, ABS_MT_TOOL_TYPE) == MT_TOOL_PALM)
            frame.palm = true;
        frame.contacts[frame.count++] = {
            id, libevdev_get_slot_value(device, i, ABS_MT_POSITION_X),
            libevdev_get_slot_value(device, i, ABS_MT_POSITION_Y)};
    }
    frame.time_us = event.time.tv_sec * 1000000LL + event.time.tv_usec;
    frame.left = libevdev_get_event_value(device, EV_KEY, BTN_LEFT);
    frame.middle = libevdev_get_event_value(device, EV_KEY, BTN_MIDDLE);
    frame.right = libevdev_get_event_value(device, EV_KEY, BTN_RIGHT);
    return FrameResult::Ready;
}

namespace {
using Device = unique_ptr<libevdev, decltype(&libevdev_free)>;

void show(const Frame& frame) {
    cout << "Contacts: " << frame.count << "  Buttons (L/M/R): "
         << frame.left << '/' << frame.middle << '/' << frame.right << endl;
}

int demo() {
    Device dev(libevdev_new(), libevdev_free);
    if (!dev) throw bad_alloc();
    input_absinfo axis{};
    axis.maximum = 1;
    libevdev_enable_event_code(dev.get(), EV_ABS, ABS_MT_SLOT, &axis);
    axis.maximum = 1000;
    for (int code : {ABS_MT_TRACKING_ID, ABS_MT_POSITION_X, ABS_MT_POSITION_Y})
        libevdev_enable_event_code(dev.get(), EV_ABS, code, &axis);
    cout << "Synthetic demo (no hardware access)\n";
    for (int count : {0, 1, 2, 1, 0}) {
        for (int i = 0; i < 2; ++i)
            libevdev_set_slot_value(dev.get(), i, ABS_MT_TRACKING_ID, i < count ? i : -1);
        Frame frame;
        if (capture_frame(dev.get(), {{}, EV_SYN, SYN_REPORT, 0}, frame) != FrameResult::Ready)
            throw runtime_error("Cannot simulate contacts.");
        show(frame);
    }
    return 0;
}

}

FrameResult TouchpadReader::read_frame(Frame& frame) {
    auto* dev = raw;
    input_event event{};
    for (;;) {
        int rc = libevdev_next_event(dev, LIBEVDEV_READ_FLAG_NORMAL, &event);
        if (rc == -EAGAIN) return FrameResult::Pending;
        if (rc == -EINTR) continue;
        if (rc != LIBEVDEV_READ_STATUS_SUCCESS) return FrameResult::Lost;
        auto result = capture_frame(dev, event, frame);
        if (result != FrameResult::Pending) return result;
    }
}

TouchpadReader::TouchpadReader(const Touchpad& pad) {
    try {
        fd = open(pad.node.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
        if (fd < 0) throw runtime_error("Cannot open the selected touchpad.");
        if (libevdev_new_from_fd(fd, &raw) < 0) throw runtime_error("Cannot initialize libevdev.");

        if (select_touchpad(discover_touchpads(), pad.id).node != pad.node ||
            !libevdev_get_name(raw) || pad.name != libevdev_get_name(raw) ||
            libevdev_has_event_code(raw, EV_KEY, KEY_A) ||
            !libevdev_has_event_code(raw, EV_ABS, ABS_MT_POSITION_X) ||
            !libevdev_has_event_code(raw, EV_ABS, ABS_MT_POSITION_Y) ||
            !libevdev_has_event_code(raw, EV_ABS, ABS_MT_TRACKING_ID) ||
            libevdev_get_num_slots(raw) <= 0 || libevdev_get_num_slots(raw) > 64 ||
            libevdev_set_clock_id(raw, CLOCK_MONOTONIC) < 0)
            throw runtime_error("Touchpad changed or lacks required capabilities.");

    } catch (...) {
        if (raw) libevdev_free(raw);
        if (fd >= 0) close(fd);
        throw;
    }
}

TouchpadReader::~TouchpadReader() {
    libevdev_free(raw);
    close(fd);
}

int observe(string_view id, const FrameHandler& on_frame, string_view instructions) {
    if (!on_frame && id == "--demo") return demo();
    if (geteuid() == 0) throw runtime_error("Run observe as your desktop user.");
    auto pad = select_touchpad(discover_touchpads(), id);
    Session session;
    TouchpadReader reader(pad);
    int fd = reader.fd;
    cout << "Observing " << pad.name << " (read-only). Ctrl+C to stop." << endl;
    if (!instructions.empty()) cout << instructions << endl;
    pollfd inputs[] = {{session.fd(), POLLIN, 0}, {fd, POLLIN, 0}};
    InputSafety safety;
    Frame last;
    last.count = -1;
    for (;;) {
        if (poll(inputs, 2, -1) < 0) {
            if (errno == EINTR) continue;
            throw runtime_error("Input wait failed.");
        }
        if ((inputs[0].revents & ~POLLIN) || (inputs[0].revents && !session.active())) {
            cout << "Observation ended on session change.\n";
            return 0;
        }
        if (inputs[1].revents & ~POLLIN) throw runtime_error("Touchpad disconnected.");
        if (!(inputs[1].revents & POLLIN)) continue;
        Frame frame;
        for (;;) {
            auto result = reader.read_frame(frame);
            if (result == FrameResult::Pending) break;
            // A busy device can keep libevdev readable across a session switch.
            if (result == FrameResult::Ready && !session.active()) {
                cout << "Observation ended on session change.\n";
                return 0;
            }
            chrono::microseconds age{};
            if (result == FrameResult::Ready) {
                timespec now{};
                if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
                    throw runtime_error("Cannot verify input timestamps.");
                age = chrono::microseconds(now.tv_sec * 1000000LL + now.tv_nsec / 1000 - frame.time_us);
            }
            if (safety.should_stop(result, age)) {
                if (result == FrameResult::Lost) throw runtime_error("Input stream lost. Restart observe.");
                throw runtime_error("Input processing fell behind. Observation stopped. Restart manually.");
            }
            if (on_frame) {
                if (on_frame(frame, reader.raw)) return 0;
                continue;
            }
            if (last.count != frame.count || last.left != frame.left ||
                last.right != frame.right || last.middle != frame.middle) show(frame);
            last = frame;
        }
    }
}
