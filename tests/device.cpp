#include "device.hpp"
#include <cassert>
#include <stdexcept>

using namespace std;

int main() {
    Touchpad apple{"/dev/input/event9", "Magic Trackpad", "bt-apple", true, true};
    Touchpad local{"/dev/input/event4", "Built in", "i2c", true, false};
    auto rejected = [](vector<Touchpad> pads, string id = {}) {
        try { select_touchpad(pads, id); }
        catch (const runtime_error&) { return true; }
        return false;
    };
    assert(rejected({}));
    assert(rejected({local}));
    assert(rejected({apple, local}));
    assert(rejected({apple, apple}, apple.id));
    assert(rejected({apple}, apple.node));
    assert(touchpad_event(local.node, true, false));
    assert(!touchpad_event(local.node, false, true));
    assert(!touchpad_event(local.node, true, true));
    assert(!touchpad_event("/dev/input/mouse0", true, false));
    vector<Touchpad> pads{local, apple};
    assert(select_touchpad(pads, apple.id).node == apple.node);
    pads[1].node = "/dev/input/event15";
    assert(select_touchpad(pads, apple.id).node == "/dev/input/event15");
    apple.multitouch = false;
    assert(rejected({apple}));
}
