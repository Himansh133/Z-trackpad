#include "zones.hpp"
#include <cassert>
#include <iostream>

using namespace std;

int main() {
    Config config;
    Bounds bounds{100,1100,200,1200};
    Zones zones(config, bounds);
    Frame frame;
    auto touch = [&](int x, int y, int count = 1, bool palm = false) {
        frame.count = count;
        frame.contacts[0] = {7, x + 100, y + 200};
        frame.palm = palm;
        frame.time_us += 50000;
        return zones.match_zone(frame);
    };
    auto lift = [&] { return touch(0, 0, 0); };
    auto tap = [&](int x, int y) { assert(!touch(x,y)); return lift(); };
    assert(!touch(500,500) && !touch(980,500) && !touch(980,200) && !lift());
    assert(!touch(980,500) && !touch(980,480) && !lift());
    assert(!touch(970,600) && !touch(860,400));
    assert(lift().value().name == "volume-up");
    assert(!touch(970,500) && !touch(650,250) && !lift());
    assert(!touch(980,500) && !touch(980,390));
    auto volume = lift();
    assert(volume && volume->name == "volume-up" && volume->step == 5);
    assert(!touch(980,500) && !touch(980,400));
    assert(lift().value().name == "volume-up");
    assert(!touch(980,150) && !touch(980,850));
    auto capped = lift();
    assert(capped && capped->name == "volume-down" && capped->step == 20);
    // A slide starting in the edge can finish inside a corner.
    assert(!touch(970,500) && !touch(970,50));
    assert(lift().value().name == "volume-up");
    assert(!touch(20,500) && !touch(20,800));
    auto brightness = lift();
    assert(brightness && brightness->name == "brightness-down" && brightness->step == 15);
    assert(!touch(990,500) && !touch(990,200,2) && !touch(990,100) && !lift());
    assert(!touch(990,500,1,true) && !touch(990,100) && !lift());
    assert(!touch(10,10) && !touch(10,500) && !lift());
    assert(!tap(10,10) && !tap(990,10));
    frame.time_us += 500000;
    assert(!tap(990,10));
    auto corner = tap(990,10);
    assert(corner && corner->name == "https://chatgpt.com" && !lift());
    assert(!tap(10,990) && tap(10,990).value().name == "mute");
    assert(!tap(990,990) && tap(990,990).value().name == "play-pause");
    assert(!tap(10,10) && tap(10,10).value().name == "https://claude.ai");
    assert(!tap(500,20));
    config.top_enabled = true;
    zones = Zones(config, bounds);
    assert(tap(500,20).value().name == "play-pause");
    assert(tap(200,20).value().name == "previous");
    assert(tap(800,20).value().name == "next");
    frame.left = true;
    assert(!tap(500,20));
    cout << "Zone checks passed.\n";
}
