#include "hud.hpp"
#include "feedback.hpp"
#include <cassert>
using namespace std;

int main() {
    assert(level_title(false, 15, 20, false) == "Brightness   20%   (+5)");
    assert(level_title(true, 46, 36, false) == "Volume   36%   (-10)");
    assert(level_title(true, 99, 100, false) == "Volume   100%   (+1)");
    assert(level_title(true, 0, 0, true) == "Volume (muted)   0%   (0)");
    assert(hud_fraction(-1) == 0);
    assert(hud_fraction(0) == 0);
    assert(hud_fraction(46) == .46);
    assert(hud_fraction(100) == 1);
    assert(hud_fraction(110) == 1);
}
