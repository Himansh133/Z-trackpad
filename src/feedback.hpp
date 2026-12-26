#pragma once
#include "actions.hpp"
#include <cstdint>

std::string level_title(bool volume, int before, int current, bool muted);

class SliderWorker {
    int fd = -1;
    pid_t pid = -1;
public:
    SliderWorker();
    SliderWorker(const SliderWorker&) = delete;
    ~SliderWorker();
    void submit(const Action& action, int64_t gesture);
};
