#pragma once

#include <span>
#include <string_view>
#include <string>
#include <vector>

struct Touchpad {
    std::string node, name, id;
    bool multitouch, readable;
};

bool touchpad_event(std::string_view node, bool touchpad, bool keyboard);
std::vector<Touchpad> discover_touchpads();
Touchpad select_touchpad(std::span<const Touchpad> pads, std::string_view id = {});
