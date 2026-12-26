#pragma once
#include <functional>

#include "observer.hpp"
#include <chrono>

class InputSafety {
    int late = 0;
    bool stopped = false;
public:
    bool should_stop(FrameResult result, std::chrono::microseconds age);
};

enum class OwnerExit { Completed, Failed, TimedOut };
using OwnerLoop = std::function<int(int)>;
OwnerExit supervise_owner(OwnerLoop run);
bool report_progress(int heartbeat_fd);
