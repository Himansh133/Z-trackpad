#pragma once

#include <memory>


class Hud {
    struct WindowState;
    std::unique_ptr<WindowState> state;
public:
    Hud();
    ~Hud();
    bool show(bool volume, int level, bool muted);
    void hide();
};

double hud_fraction(int level);
int hud_demo();
