#pragma once

#include "zones.hpp"
#include <vector>

struct DrawPoint { double x, y; };
using Stroke = std::vector<DrawPoint>;

char recognize(const Stroke& first, const Stroke& second = {});
Action drawing_action(char letter);

class Drawing {
    enum class Phase { Idle, Holding, Releasing, Armed, Drawing, Blocked };
    Phase phase = Phase::Idle;
    Bounds bounds;
    std::array<Contact, 3> held{};
    Stroke stroke, first_line;
    int finger{};
    int64_t since{};
public:
    explicit Drawing(Bounds bounds) : bounds(bounds) {}
    char update(const Frame&, std::ostream&);
};

int drawing_observe(std::string_view id, bool run);
