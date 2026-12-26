#include "zones.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

using namespace std;

namespace {
constexpr int none = -1, left_edge = 4, right_edge = 5, strip = 6;

int region(double x, double y) {
    if (x < 0 || y < 0 || x > 1 || y > 1) return none;
    if ((x <= .12 || x >= .88) && (y <= .12 || y >= .88))
        return (y >= .88 ? 2 : 0) + (x >= .88 ? 1 : 0);
    if (x <= .12) return left_edge;
    if (x >= .88) return right_edge;
    if (y <= .09) return strip + (x < .37 ? 0 : x < .63 ? 1 : 2);
    return none;
}
}

optional<Action> Zones::match_zone(const Frame& frame, bool live) {
    if (!blocked) hint = {};
    if (frame.palm || frame.count > 1 || frame.left || frame.right || frame.middle ||
        bounds.max_x <= bounds.min_x || bounds.max_y <= bounds.min_y) blocked = true;
    if (blocked) {
        if (hint.empty()) hint = "Use one finger without pressing a button.";
        prior = zone = none;
        blocked = frame.count != 0;
        return nullopt;
    }
    if (frame.count == 1) {
        auto point = frame.contacts[0];
        double x = (double(point.x) - bounds.min_x) / (double(bounds.max_x) - bounds.min_x);
        double next = (double(point.y) - bounds.min_y) / (double(bounds.max_y) - bounds.min_y);
        int current = region(x, next);
        if (zone == none) {
            zone = current;
            contact = point.id;
            x0 = x;
            y0 = next;
            down = frame.time_us;
            if (zone != prior || down < up || down - up > 300000) prior = none;
        }
        y = next;
        bool slider = zone == left_edge || zone == right_edge;
        // Corners reserve tap starts. A vertical slide can continue into them.
        bool same_edge = (zone == left_edge && x >= 0 && x <= .18) ||
                         (zone == right_edge && x >= .82 && x <= 1);
        if ((!same_edge && current != zone) || zone == none || contact != point.id ||
            (!slider && (abs(x - x0) > .04 || abs(y - y0) > .04))) {
            hint = zone == none ? "Started outside a zone. Try the outer 12% near mid-height."
                                : "Contact changed or left its starting zone.";
            blocked = true;
            prior = none;
        } else if (live && slider && abs(y0 - y) >= .10 - 1e-9) {
            string target = zone == left_edge ? "brightness-" : "volume-";
            target += y < y0 ? "up" : "down";
            y0 = y;
            return Action{target, min(config.step, 5)};
        }
        return nullopt;
    }
    if (zone == none) return nullopt;
    int completed = zone;
    zone = none;
    if (completed == left_edge || completed == right_edge) {
        if (live) return nullopt;
        double distance = y0 - y;
        int steps = static_cast<int>(abs(distance) * 10 + 1e-6);
        if (steps == 0) {
            hint = "Slide vertically at least 10% of the pad height.";
            return nullopt;
        }
        string target = completed == left_edge ? "brightness-" : "volume-";
        return Action{target + (distance > 0 ? "up" : "down"), min(20, config.step * steps)};
    }
    if (frame.time_us < down || frame.time_us - down > 200000) {
        prior = none;
        return nullopt;
    }
    if (completed >= strip) {
        if (!config.top_enabled) {
            hint = "Top strip disabled.";
            return nullopt;
        }
        return Action{config.top[completed - strip], config.step};
    }
    if (prior != completed) {
        hint = "First corner tap. Tap again within 300 ms.";
        prior = completed;
        up = frame.time_us;
        return nullopt;
    }
    prior = none;
    return Action{config.corners[completed], config.step};
}

int zone_demo() {
    Zones zones(load_config(), {0, 1000, 0, 1000});
    Frame frame;
    auto input = [&](int x, int y, int count) {
        frame.time_us += 50000;
        frame.count = count;
        frame.contacts[0] = {1, x, y};
        if (auto action = zones.match_zone(frame))
            cout << "Preview: " << action->name << " (step " << action->step << "%)\n";
    };
    cout << "Synthetic zones. No device access or actions.\n";
    for (int x : {20, 980}) {
        input(x, 500, 1);
        input(x, 390, 1);
        input(x, 390, 0);
    }
    for (int y : {20, 980})
        for (int x : {20, 980})
            for (int i = 0; i < 2; ++i) {
                input(x, y, 1);
                input(x, y, 0);
            }
    for (int x : {200, 500, 800}) {
        input(x, 20, 1);
        input(x, 20, 0);
    }
    return 0;
}
