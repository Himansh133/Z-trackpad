#pragma once
#include "safety.hpp"
#include <functional>

struct InputState {
    bool activated, supervised, active_session;
    bool contacts, buttons;
};

class SpecialMode {
    std::function<bool(bool)> set_grab;
    bool held = false;
public:
    explicit SpecialMode(std::function<bool(bool)> grab) : set_grab(grab) {}
    SpecialMode(const SpecialMode&) = delete;
    ~SpecialMode() { release(); }
    bool try_enter_special(const InputState& state);
    bool check(bool session_active, bool healthy, bool cancelled);
    void release();
};

int handoff(std::string_view id);

using FrameHandler = std::function<bool(const Frame&, libevdev*)>;
OwnerExit supervised_trial(const Touchpad& pad, const FrameHandler& handler);
