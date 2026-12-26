#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <libevdev/libevdev.h>
#include <string_view>

struct Contact {
    int id, x, y;
};
struct Frame {
    std::array<Contact, 64> contacts{};
    int count{};
    bool left{}, middle{}, right{};
    bool palm{};
    int64_t time_us{};
};
enum class FrameResult { Pending, Ready, Lost };
FrameResult capture_frame(libevdev* device, const input_event& event, Frame& frame);
using FrameHandler = std::function<bool(const Frame&, libevdev*)>;
int observe(std::string_view id, const FrameHandler& on_frame = {},
            std::string_view instructions = {});

struct Touchpad;
struct TouchpadReader {
    int fd = -1;
    libevdev* raw = nullptr;
    explicit TouchpadReader(const Touchpad& pad);
    TouchpadReader(const TouchpadReader&) = delete;
    ~TouchpadReader();
    FrameResult read_frame(Frame& frame);
};
