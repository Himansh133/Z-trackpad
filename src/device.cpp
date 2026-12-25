#include "device.hpp"

#include <charconv>
#include <libudev.h>
#include <linux/input.h>
#include <memory>
#include <stdexcept>
#include <unistd.h>

using namespace std;

bool touchpad_event(string_view node, bool touchpad, bool keyboard) {
    return touchpad && !keyboard && node.starts_with("/dev/input/event");
}

namespace {
string value(const char* s) { return s ? s : ""; }

bool has_slots(string bits) {
    // sysfs lists the most significant word first, with spaces between words.
    erase(bits, ' ');
    unsigned long long mask{};
    const char* end = bits.data() + bits.size();
    auto parsed = from_chars(bits.data(), end, mask, 16);
    constexpr auto needed = (1ULL << ABS_MT_SLOT) | (1ULL << ABS_MT_TRACKING_ID)
                          | (1ULL << ABS_MT_POSITION_X) | (1ULL << ABS_MT_POSITION_Y);
    return parsed.ec == errc{} && (mask & needed) == needed;
}
}

vector<Touchpad> discover_touchpads() {
    unique_ptr<udev, decltype(&udev_unref)> context(udev_new(), udev_unref);
    if (!context) throw runtime_error("Cannot initialize udev");
    unique_ptr<udev_enumerate, decltype(&udev_enumerate_unref)> scan(
        udev_enumerate_new(context.get()), udev_enumerate_unref);
    if (!scan || udev_enumerate_add_match_subsystem(scan.get(), "input") < 0 ||
        udev_enumerate_add_match_sysname(scan.get(), "event*") < 0 ||
        udev_enumerate_scan_devices(scan.get()) < 0)
        throw runtime_error("Cannot enumerate input devices");

    vector<Touchpad> result;
    udev_list_entry* entry;
    udev_list_entry_foreach(entry, udev_enumerate_get_list_entry(scan.get())) {
        unique_ptr<udev_device, decltype(&udev_device_unref)> device(
            udev_device_new_from_syspath(context.get(), udev_list_entry_get_name(entry)),
            udev_device_unref);
        if (!device) continue;
        auto prop = [&](const char* key) {
            return value(udev_device_get_property_value(device.get(), key));
        };
        string node = value(udev_device_get_devnode(device.get()));
        if (!touchpad_event(node, prop("ID_INPUT_TOUCHPAD") == "1",
                            prop("ID_INPUT_KEYBOARD") == "1")) continue;
        auto* parent = udev_device_get_parent(device.get());
        if (!parent) continue;
        auto attr = [&](const char* key) {
            return value(udev_device_get_sysattr_value(parent, key));
        };
        string location = attr("uniq");
        if (location.empty()) location = prop("ID_PATH");
        string id = attr("id/vendor") + ":" + attr("id/product") + "@" + location;
        result.push_back({node, attr("name"), id, has_slots(attr("capabilities/abs")),
                          access(node.c_str(), R_OK) == 0});
    }
    return result;
}

Touchpad select_touchpad(span<const Touchpad> pads, string_view id) {
    const Touchpad* selected = nullptr;
    for (const auto& pad : pads) {
        if (!id.empty() && id != pad.id) continue;
        if (selected) throw runtime_error("Ambiguous touchpad selection. Specify a unique ID from doctor.");
        selected = &pad;
    }
    if (!selected) throw runtime_error("No matching touchpad. Run trackpad doctor.");
    if (!selected->multitouch) throw runtime_error("Multitouch slot reporting is unavailable.");
    if (!selected->readable) throw runtime_error("Read access required for " + selected->node +
                                                ". See README.md for scoped access.");
    return *selected;
}
