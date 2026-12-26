#include "mode.hpp"
#include <cassert>
#include <sstream>

using namespace std;

int main() {
    ZonePreview preview({}, {0,1000,0,1000});
    ostringstream out;
    Frame frame;
    auto feed = [&](int x, int y, int count) {
        frame.count = count;
        frame.contacts[0] = {1, x, y};
        frame.time_us += 50000;
        return preview.update(frame, out);
    };
    auto lift = [&]() { return feed(0,0,0); };
    assert(!feed(500,500,1) && !feed(980,400,1) && !lift());
    assert(out.str().find("outside") != string::npos);
    assert(!feed(980,500,1) && !feed(980,490,1) && !lift());
    assert(out.str().find("10%") != string::npos);
    assert(!feed(980,500,1) && !feed(980,350,1));
    auto action = lift();
    assert(action && action->name == "volume-up" && !lift());
    assert(out.str().find("Preview: volume-up") != string::npos);
    assert(!feed(10,10,1) && !lift());
    assert(out.str().find("First corner tap") != string::npos);
    assert(!feed(10,10,1) && lift().value().name == "https://claude.ai");

    Config config;
    config.corners[1] = "volume-up";
    config.top_enabled = true;
    config.top[1] = "volume-down";
    preview = ZonePreview(config, {0,1000,0,1000}, ZoneMode::Volume);
    assert(!feed(970,700,1) && !feed(900,300,1));
    auto up = lift();
    assert(up && up->name == "volume-up" && up->step == 5);
    assert(!feed(910,300,1) && !feed(850,700,1));
    auto down = lift();
    assert(down && down->name == "volume-down" && down->step == 5);
    assert(!feed(20,400,1) && !feed(20,700,1) && !lift());
    assert(!feed(970,10,1) && !lift() && !feed(970,10,1) && !lift());
    assert(!feed(500,10,1) && !lift());
}
