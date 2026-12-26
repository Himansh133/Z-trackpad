#include "zones.hpp"
#include "device.hpp"
#include "mode.hpp"
#include "session.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <sys/socket.h>
#include <unistd.h>

using namespace std;

namespace {
constexpr int none = -1, left_edge = 4, right_edge = 5, strip = 6;

int region(double x, double y) {
    if (x < 0 || y < 0 || x > 1 || y > 1) return none;
    if ((x <= .12 || x >= .88) && (y <= .12 || y >= .88))
        return (y >= .88 ? 2 : 0) + (x >= .88 ? 1 : 0);
    if (x <= .08) return left_edge;
    if (x >= .92) return right_edge;
    if (y <= .09) return strip + (x < .37 ? 0 : x < .63 ? 1 : 2);
    return none;
}
}

optional<Action> Zones::match_zone(const Frame& frame) {
    if (frame.palm || frame.count > 1 || frame.left || frame.right || frame.middle ||
        bounds.max_x <= bounds.min_x || bounds.max_y <= bounds.min_y) blocked = true;
    if (blocked) {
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
        if (current != zone || zone == none || contact != point.id ||
            (!slider && (abs(x - x0) > .04 || abs(y - y0) > .04))) {
            blocked = true;
            prior = none;
        }
        return nullopt;
    }
    if (zone == none) return nullopt;
    int completed = zone;
    zone = none;
    if (completed == left_edge || completed == right_edge) {
        double distance = y0 - y;
        int steps = static_cast<int>(abs(distance) * 10 + 1e-6);
        if (steps == 0) return nullopt;
        string target = completed == left_edge ? "brightness-" : "volume-";
        return Action{target + (distance > 0 ? "up" : "down"), min(20, config.step * steps)};
    }
    if (frame.time_us < down || frame.time_us - down > 200000) {
        prior = none;
        return nullopt;
    }
    if (completed >= strip) {
        if (!config.top_enabled) return nullopt;
        return Action{config.top[completed - strip], config.step};
    }
    if (prior != completed) {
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

int zone_trial(string_view id) {
    if (!isatty(STDIN_FILENO)) throw runtime_error("Use an interactive desktop terminal.");
    auto config = load_config();
    handoff(id);
    cout << "Test a fresh click, scroll and pointer movement. If all work and no click leaked\n"
            "during the trial, lift all fingers and type VERIFIED to run one mapped action.\n"
            "Anything else cancels: " << flush;
    string answer;
    if (!getline(cin, answer) || answer != "VERIFIED") return 0;
    auto pad = select_touchpad(discover_touchpads(), id);
    Session session;
    cout << "One zone gesture, five seconds maximum. Ctrl+C cancels.\n" << flush;

    // Only the child opens the touchpad. Keep its one proposed action pending until
    // the supervisor confirms a successful exit and the session is still active.
    int channel[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, channel))
        throw runtime_error("Cannot create action channel.");
    optional<Zones> matcher;
    auto result = supervised_trial(pad, [&](const Frame& frame, libevdev* dev) {
        if (!matcher) {
            auto* x = libevdev_get_abs_info(dev, ABS_MT_POSITION_X);
            auto* y = libevdev_get_abs_info(dev, ABS_MT_POSITION_Y);
            matcher.emplace(config, Bounds{x->minimum, x->maximum, y->minimum, y->maximum});
        }
        auto action = matcher->match_zone(frame);
        if (!action) return false;
        string message(1, static_cast<char>(action->step));
        message += action->name;
        if (send(channel[1], message.data(), message.size(), MSG_NOSIGNAL) !=
            static_cast<ssize_t>(message.size()))
            throw runtime_error("Unable to propose action.");
        return true;
    });
    close(channel[1]);
    array<char, 65537> packet{};
    auto size = recv(channel[0], packet.data(), packet.size(), MSG_TRUNC);
    close(channel[0]);
    if (result != OwnerExit::Completed || !session.active())
        throw runtime_error("Session or trial ended unexpectedly. Action discarded.");
    if (size == 0) {
        cout << "No matching zone. Native input restored.\n";
        return 0;
    }
    if (size < 2 || size > static_cast<ssize_t>(packet.size()))
        throw runtime_error("Invalid action response.");
    Action selected{string(packet.data() + 1, size - 1), packet[0]};
    if (selected.name == "off") return 0;
    cout << "Running " << selected.name << endl;
    if (!dispatch(selected).finish()) throw runtime_error("Action failed.");
    return 0;
}
