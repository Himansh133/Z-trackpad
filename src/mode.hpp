#pragma once
#include "zones.hpp"
#include <iosfwd>

enum class ZoneMode { Preview, Confirm, Volume, Brightness, Sliders };

class ZonePreview {
    Zones zones;
    bool touching = false;
    ZoneMode mode;
public:
    ZonePreview(Config config, Bounds bounds, ZoneMode mode = ZoneMode::Preview);
    std::optional<Action> update(const Frame&, std::ostream&);
};

int zone_observe(std::string_view id, ZoneMode mode);
