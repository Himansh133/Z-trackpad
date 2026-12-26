#pragma once
#include "actions.hpp"
#include "observer.hpp"
#include <optional>

struct Bounds {
    int min_x, max_x, min_y, max_y;
};

class Zones {
    Config config;
    Bounds bounds;
    int zone = -1, prior = -1, contact = -1;
    double x0{}, y0{}, y{};
    int64_t down{}, up{};
    bool blocked = false;
public:
    Zones(Config config, Bounds bounds) : config(config), bounds(bounds) {}
    std::optional<Action> match_zone(const Frame& frame);
};

int zone_demo();
int zone_trial(std::string_view id);
