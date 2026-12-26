#include "mode.hpp"
#include "session.hpp"

#include <algorithm>
#include "feedback.hpp"
#include <iostream>
#include <stdexcept>
#include <unistd.h>

using namespace std;

ZonePreview::ZonePreview(Config config, Bounds bounds, ZoneMode mode)
    : zones([&] {
          if (mode == ZoneMode::Volume || mode == ZoneMode::Brightness || mode == ZoneMode::Sliders) {
              config.corners.fill("off");
              config.top_enabled = false;
          }
          return config;
      }(), bounds), mode(mode) {}

optional<Action> ZonePreview::update(const Frame& frame, ostream& out) {
    const bool live = mode == ZoneMode::Volume || mode == ZoneMode::Brightness || mode == ZoneMode::Sliders;
    auto action = zones.match_zone(frame, live);
    if (live) {
        if (!action || !frame.count) return nullopt;
        if (mode == ZoneMode::Volume && !action->name.starts_with("volume-")) return nullopt;
        if (mode == ZoneMode::Brightness && !action->name.starts_with("brightness-")) return nullopt;
        return action;
    }
    if (touching && !frame.count) {
        if (action) out << "Preview: " << action->name << " (step " << action->step << "%)" << endl;
        else if (!zones.feedback().empty()) out << zones.feedback() << endl;
        else out << "No match. Try a shorter tap." << endl;
    }
    touching = frame.count > 0;
    return action;
}

int zone_observe(string_view id, ZoneMode mode) {
    const bool confirm = mode == ZoneMode::Confirm;
    const bool live = mode == ZoneMode::Volume || mode == ZoneMode::Brightness || mode == ZoneMode::Sliders;
    optional<SliderWorker> worker;
    if (live) worker.emplace();
    int64_t gesture = 0;
    bool touching = false;
    if (confirm && !isatty(STDIN_FILENO))
        throw runtime_error("Use an interactive terminal to confirm an action.");
    const auto config = load_config();
    optional<ZonePreview> preview;
    optional<Action> pending;
    auto result = observe(id, [&](const Frame& frame, libevdev* dev) {
        if (!preview) {
            auto* x = libevdev_get_abs_info(dev, ABS_MT_POSITION_X);
            auto* y = libevdev_get_abs_info(dev, ABS_MT_POSITION_Y);
            preview.emplace(config, Bounds{x->minimum, x->maximum, y->minimum, y->maximum}, mode);
        }
        pending = preview->update(frame, cout);
        if (frame.count && !touching) gesture = frame.time_us;
        touching = frame.count > 0;
        if (worker && pending) worker->submit(*pending, gesture);
        return confirm && pending.has_value();
    }, mode == ZoneMode::Sliders ? "LIVE left edge: brightness. Right edge: volume. Normal cursor input stays active."
               : mode == ZoneMode::Brightness ? "LIVE brightness only. Slide vertically on the left edge."
               : mode == ZoneMode::Volume ? "LIVE volume only. Slide vertically on the right edge. Normal pointer input stays active."
               : confirm ? "Normal taps stay active. First match prompts for confirmation."
               : "Preview only. No actions will run. Normal taps stay active.");
    // The reader has closed before any prompt or action.
    if (result || !confirm || !pending || pending->name == "off") return result;
    Session session;
    cout << "Type RUN to apply this action once, or Enter to cancel: " << flush;
    string answer;
    if (!getline(cin, answer) || answer != "RUN" || !session.active()) return 0;
    if (!dispatch(*pending).finish()) throw runtime_error("Action failed.");
    return 0;
}
