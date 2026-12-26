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
    std::string_view hint;
public:
    Zones(Config config, Bounds bounds) : config(config), bounds(bounds) {}
    std::string_view feedback() const { return hint; }
    std::optional<Action> match_zone(const Frame& frame, bool live = false);
};

int zone_demo();
