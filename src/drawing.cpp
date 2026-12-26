#include "drawing.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <sys/wait.h>

using namespace std;

namespace {
constexpr size_t samples = 24;

double distance(DrawPoint a, DrawPoint b) {
    return hypot(a.x - b.x, a.y - b.y);
}

array<DrawPoint, samples> normalized(const Stroke& points) {
    vector<double> lengths(points.size());
    for (size_t i = 1; i < points.size(); ++i)
        lengths[i] = lengths[i-1] + distance(points[i], points[i-1]);
    auto [left, right] = minmax_element(points.begin(), points.end(),
        [](auto a, auto b) { return a.x < b.x; });
    auto [top, bottom] = minmax_element(points.begin(), points.end(),
        [](auto a, auto b) { return a.y < b.y; });
    array<DrawPoint, samples> result{};
    size_t segment = 1;
    for (size_t i = 0; i < samples; ++i) {
        double target = lengths.back() * i / (samples - 1);
        while (segment + 1 < points.size() && lengths[segment] < target) ++segment;
        double length = lengths[segment] - lengths[segment-1];
        double t = length > 0 ? (target - lengths[segment-1]) / length : 0;
        result[i] = {
            (lerp(points[segment-1].x, points[segment].x, t) - left->x) / (right->x - left->x),
            (lerp(points[segment-1].y, points[segment].y, t) - top->y) / (bottom->y - top->y)
        };
    }
    return result;
}

bool straight(const Stroke& stroke, bool horizontal) {
    if (stroke.size() < 2) return false;
    auto a = stroke.front(), b = stroke.back();
    if (!horizontal) { swap(a.x, a.y); swap(b.x, b.y); }
    double span = abs(b.x - a.x);
    if (span < .08 || abs(b.y - a.y) > .22 * span) return false;
    double length = 0;
    for (size_t i = 0; i < stroke.size(); ++i) {
        double side = horizontal ? stroke[i].y : stroke[i].x;
        if (abs(side - (a.y + b.y) / 2) > .22 * span) return false;
        if (i) length += distance(stroke[i-1], stroke[i]);
    }
    return length < 1.3 * span;
}
}

char recognize(const Stroke& first, const Stroke& second) {
    if (!second.empty()) {
        if (!straight(first, true) || !straight(second, false)) return 0;
        auto a = first.front(), b = first.back();
        auto top = min(second.front().y, second.back().y);
        double width = abs(a.x - b.x);
        double height = abs(second.front().y - second.back().y);
        double center = (second.front().x + second.back().x) / 2;
        return abs(center - (a.x + b.x) / 2) < .22 * width &&
               abs(top - (a.y + b.y) / 2) < .24 * height &&
               height > .55 * width && height < 2.5 * width ? 'T' : 0;
    }
    if (first.size() < 6) return 0;
    auto [left, right] = minmax_element(first.begin(), first.end(),
        [](auto a, auto b) { return a.x < b.x; });
    auto [top, bottom] = minmax_element(first.begin(), first.end(),
        [](auto a, auto b) { return a.y < b.y; });
    double width = right->x - left->x, height = bottom->y - top->y;
    if (width < .06 || height < .09 || width < .25 * height || width > 1.7 * height ||
        abs(first.front().y - first.back().y) < .58 * height) return 0;

    static const auto c = normalized({{8,1},{5,0},{2,1},{0,3},{0,7},{2,9},{5,10},{8,9}});
    static const auto s = normalized({{8,1},{5,0},{2,1},{0,3},{2,4},{6,6},{8,7},{6,9},{3,10},{0,9}});
    auto path = normalized(first);
    if (path.front().y > path.back().y) reverse(path.begin(), path.end());
    auto score = [&](const auto& model) {
        double sum = 0;
        for (size_t i = 0; i < samples; ++i) sum += distance(path[i], model[i]);
        return sum / samples;
    };
    double cs = score(c), ss = score(s);
    if (min(cs, ss) > .21 || abs(cs - ss) < .075) return 0;
    return cs < ss ? 'C' : 'S';
}

Action drawing_action(char letter) {
    switch (letter) {
    case 'S': return {"launch-slack"};
    case 'C': return {"https://chatgpt.com"};
    case 'T': return {"desktop:org.gnome.Terminal"};
    default: return {"off"};
    }
}

char Drawing::update(const Frame& frame, ostream& out) {
    const auto elapsed = frame.time_us - since;
    auto reject = [&](string_view reason) {
        if (!reason.empty() && (phase == Phase::Armed || phase == Phase::Drawing)) out << reason << endl;
        phase = frame.count ? Phase::Blocked : Phase::Idle;
        stroke.clear();
        bar.clear();
    };
    if (frame.palm || frame.left || frame.middle || frame.right || frame.count > 3) {
        reject("Drawing cancelled. Use one finger and avoid clicking.");
        return 0;
    }
    const double width = double(bounds.max_x) - bounds.min_x;
    const double height = double(bounds.max_y) - bounds.min_y;
    switch (phase) {
    case Phase::Blocked:
        if (!frame.count) phase = Phase::Idle;
        break;
    case Phase::Idle:
        if (frame.count == 3) {
            copy_n(frame.contacts.begin(), 3, held.begin());
            since = frame.time_us;
            phase = Phase::Holding;
        }
        break;
    case Phase::Holding:
        if (frame.count < 3 && elapsed >= 250000 && elapsed <= 3000000) {
            phase = Phase::Releasing;
        } else if (frame.count < 3 || elapsed > 3000000) {
            reject("");
        } else {
            for (int i = 0; i < 3; ++i) {
                const auto& contact = frame.contacts[i];
                if (contact.id != held[i].id || abs(double(contact.x) - held[i].x) > .025 * width ||
                    abs(double(contact.y) - held[i].y) > .025 * height) {
                    reject("");
                    break;
                }
            }
        }
        if (phase != Phase::Releasing) break;
        [[fallthrough]];
    case Phase::Releasing:
        if (frame.count == 3 || elapsed > 3000000) reject("");
        else if (!frame.count) {
            phase = Phase::Armed;
            since = frame.time_us;
            out << "Armed. Draw S, C, or T with one finger." << endl;
        }
        break;
    case Phase::Armed:
        if (elapsed > 2500000) reject("Drawing timed out. Hold three fingers to try again.");
        else if (frame.count == 1) {
            phase = Phase::Drawing;
            finger = frame.contacts[0].id;
            since = frame.time_us;
        } else if (frame.count > 1) reject("Drawing cancelled. Draw with one finger.");
        break;
    case Phase::Drawing:
        if (elapsed > 4000000 || frame.count > 1 ||
            (frame.count == 1 && frame.contacts[0].id != finger)) {
            reject("Drawing cancelled. Hold three fingers to try again.");
        } else if (!frame.count) {
            char letter = bar.empty() ? recognize(stroke) : recognize(bar, stroke);
            if (!letter && bar.empty() && straight(stroke, true)) {
                bar.swap(stroke);
                phase = Phase::Armed;
                since = frame.time_us;
                out << "Possible T. Draw the vertical stem through the middle of the bar." << endl;
                break;
            }
            reject(letter ? string_view{} : "No match. Hold three fingers to retry.");
            return letter;
        }
        break;
    }
    if (phase == Phase::Drawing && frame.count == 1) {
        auto contact = frame.contacts[0];
        DrawPoint point{(contact.x - double(bounds.min_x)) / width,
                        (contact.y - double(bounds.min_y)) / height};
        if (stroke.size() >= 512) reject("Drawing too long. Hold three fingers to retry.");
        else if (stroke.empty() || distance(stroke.back(), point) >= .003) stroke.push_back(point);
    }
    return 0;
}

int drawing_observe(string_view id, bool run) {
    optional<Drawing> drawing;
    ActionResult launch{-1};
    int result = observe(id, [&](const Frame& frame, libevdev* dev) {
        if (!drawing) {
            auto* x = libevdev_get_abs_info(dev, ABS_MT_POSITION_X);
            auto* y = libevdev_get_abs_info(dev, ABS_MT_POSITION_Y);
            if (!x || !y || x->minimum >= x->maximum || y->minimum >= y->maximum)
                throw runtime_error("Touchpad does not report usable drawing coordinates.");
            drawing.emplace(Bounds{x->minimum, x->maximum, y->minimum, y->maximum});
        }
        if (launch.pid > 0) {
            int status{};
            auto done = waitpid(launch.pid, &status, WNOHANG);
            if (done > 0) {
                launch.pid = -1;
                if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
                    cerr << "Application launch failed.\n";
            }
        }
        if (char letter = drawing->update(frame, cout)) {
            cout << "Recognized " << letter << " → "
                 << (letter == 'S' ? "Slack" : letter == 'C' ? "ChatGPT" : "Terminal") << endl;
            if (run && launch.pid <= 0) {
                launch = dispatch(drawing_action(letter));
                if (launch.pid <= 0) cerr << "Could not start application launcher.\n";
            } else if (run) cerr << "Previous launch still in progress.\n";
        }
        return false;
    }, run ? "Launch enabled. Hold three fingers still briefly, lift, then draw with one finger."
           : "Practice mode. Hold three fingers still briefly, lift, then draw with one finger.");
    if (launch.pid > 0 && !launch.finish()) cerr << "Application launch failed.\n";
    return result;
}
