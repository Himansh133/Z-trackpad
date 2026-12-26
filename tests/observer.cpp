#include "observer.hpp"
#include <cassert>
#include <memory>

using namespace std;

int main() {
    unique_ptr<libevdev, decltype(&libevdev_free)> dev(libevdev_new(), libevdev_free);
    auto* d = dev.get();
    input_absinfo axis{};
    axis.maximum = 1;
    assert(libevdev_enable_event_code(d, EV_ABS, ABS_MT_SLOT, &axis) == 0);
    axis.maximum = 2000;
    for (int code : {ABS_MT_TRACKING_ID, ABS_MT_POSITION_X, ABS_MT_POSITION_Y, ABS_MT_TOOL_TYPE})
        assert(libevdev_enable_event_code(d, EV_ABS, code, &axis) == 0);
    assert(libevdev_enable_event_code(d, EV_KEY, BTN_LEFT, nullptr) == 0);
    for (int slot : {0, 1}) {
        assert(libevdev_set_slot_value(d, slot, ABS_MT_TRACKING_ID, slot) == 0);
        assert(libevdev_set_slot_value(d, slot, ABS_MT_POSITION_X, 10 + slot) == 0);
        assert(libevdev_set_slot_value(d, slot, ABS_MT_POSITION_Y, 20 + slot) == 0);
    }
    Frame frame;
    input_event report{{2, 45}, EV_SYN, SYN_REPORT, 0};
    assert(capture_frame(d, {{}, EV_ABS, ABS_MT_POSITION_X, 11}, frame) == FrameResult::Pending);
    assert(frame.count == 0);
    assert(capture_frame(d, report, frame) == FrameResult::Ready);
    assert(frame.count == 2 && frame.time_us == 2000045);
    assert(!frame.palm);
    assert(libevdev_set_slot_value(d, 1, ABS_MT_TOOL_TYPE, MT_TOOL_PALM) == 0);
    capture_frame(d, report, frame);
    assert(frame.palm);
    libevdev_set_slot_value(d, 1, ABS_MT_TOOL_TYPE, MT_TOOL_FINGER);
    libevdev_set_slot_value(d, 1, ABS_MT_POSITION_X, 42);
    libevdev_set_event_value(d, EV_KEY, BTN_LEFT, 1);
    capture_frame(d, report, frame);
    assert(frame.left && !frame.middle && !frame.right);
    assert(frame.contacts[0].id == 0 && frame.contacts[0].x == 10);
    assert(frame.contacts[1].x == 42 && frame.contacts[1].y == 21);
    libevdev_set_slot_value(d, 0, ABS_MT_TRACKING_ID, -1);
    capture_frame(d, report, frame);
    assert(frame.count == 1 && frame.contacts[0].id == 1);
    assert(capture_frame(d, {{}, EV_SYN, SYN_DROPPED, 0}, frame) == FrameResult::Lost);
    assert(!frame.left && frame.count == 0);
}
