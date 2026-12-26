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
    assert(!feed(970,700,1));
    auto up = feed(900,300,1);
    assert(!lift());
    assert(up && up->name == "volume-up" && up->step == 5);
    assert(!feed(910,300,1));
    auto down = feed(850,700,1);
    assert(!lift());
    assert(down && down->name == "volume-down" && down->step == 5);
    assert(!feed(20,400,1) && !feed(20,700,1) && !lift());
    assert(!feed(970,10,1) && !lift() && !feed(970,10,1) && !lift());
    assert(!feed(500,10,1) && !lift());
    config.corners[0] = "brightness-up";
    config.top[1] = "brightness-down";
    preview = ZonePreview(config, {0,1000,0,1000}, ZoneMode::Brightness);
    assert(!feed(30,700,1));
    up = feed(130,300,1);
    assert(!lift());
    assert(up && up->name == "brightness-up" && up->step == 5);
    assert(!feed(80,300,1));
    down = feed(150,700,1);
    assert(!lift());
    assert(down && down->name == "brightness-down" && down->step == 5);
    assert(!feed(980,400,1) && !feed(980,700,1) && !lift());
    assert(!feed(30,10,1) && !lift() && !feed(30,10,1) && !lift());
    assert(!feed(500,10,1) && !lift());
    preview = ZonePreview(config, {0,1000,0,1000}, ZoneMode::Sliders);
    assert(!feed(950,600,1) && !feed(950,555,1));
    assert(feed(950,500,1).value().name == "volume-up");
    assert(!feed(950,490,1));
    assert(feed(950,390,1).value().name == "volume-up");
    assert(feed(950,500,1).value().name == "volume-down");
    assert(!lift());
    assert(!feed(50,300,1));
    assert(feed(50,400,1).value().name == "brightness-down");
    assert(!lift());
    assert(!feed(970,10,1) && !lift() && !feed(970,10,1) && !lift());
}
