#include "mode.hpp"
#include "session.hpp"

#include <algorithm>
#include <csignal>
#include <iostream>
#include <stdexcept>
#include <unistd.h>

using namespace std;

ZonePreview::ZonePreview(Config config, Bounds bounds, ZoneMode mode)
    : zones([&] {
          if (mode == ZoneMode::Volume) {
              config.corners.fill("off");
              config.top_enabled = false;
          }
          return config;
      }(), bounds), mode(mode) {}

optional<Action> ZonePreview::update(const Frame& frame, ostream& out) {
    auto action = zones.match_zone(frame);
    if (touching && !frame.count) {
        if (mode == ZoneMode::Volume && action) {
            if (action->name != "volume-up" && action->name != "volume-down") return nullopt;
            action->step = min(5, action->step);
            out << "Requested " << action->name << " (" << action->step << "%)" << endl;
        } else if (action) out << "Preview: " << action->name << " (step " << action->step << "%)" << endl;
        else if (!zones.feedback().empty()) out << zones.feedback() << endl;
        else out << "No match. Try a shorter tap." << endl;
    }
    touching = frame.count > 0;
    return action;
}

int zone_observe(string_view id, ZoneMode mode) {
    const bool confirm = mode == ZoneMode::Confirm;
    const bool volume = mode == ZoneMode::Volume;
    // Only the standalone volume command launches asynchronous, fire-and-forget workers.
    if (volume && signal(SIGCHLD, SIG_IGN) == SIG_ERR)
        throw runtime_error("Cannot set up audio workers.");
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
        if (volume && pending && dispatch(*pending).pid < 0)
            throw runtime_error("Cannot start audio worker.");
        return confirm && pending.has_value();
    }, volume ? "LIVE volume only. Slide vertically on the right edge and lift. Normal pointer input stays active."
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
