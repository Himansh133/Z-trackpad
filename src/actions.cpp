#include "actions.hpp"

#include <algorithm>
#include <csignal>
#include <iostream>
#include <sys/wait.h>
#include <systemd/sd-bus.h>
#include <unistd.h>

using namespace std;

int brightness_target(int current, int delta) {
    return clamp(current + delta, 1, 100);
}

namespace {
int brightness(int delta) {
    constexpr auto service = "org.gnome.SettingsDaemon.Power";
    constexpr auto path = "/org/gnome/SettingsDaemon/Power";
    constexpr auto screen = "org.gnome.SettingsDaemon.Power.Screen";
    sd_bus* bus = nullptr;
    if (sd_bus_open_user(&bus) < 0) return 1;
    int current = -1;
    bool ok = sd_bus_get_property_trivial(bus, service, path, screen, "Brightness",
                                          nullptr, 'i', &current) >= 0 &&
              current >= 0 && current <= 100 &&
              sd_bus_set_property(bus, service, path, screen, "Brightness", nullptr,
                                  "i", brightness_target(current, delta)) >= 0;
    sd_bus_unref(bus);
    return ok ? 0 : 1;
}
}

ActionResult dispatch(const Action& action) {
    const auto& name = action.name;
    if (name == "off" || action.step < 1 || action.step > 20) return {-1};
    pid_t pid = fork();
    if (pid != 0) return {pid};
    // Only the action worker may block on the desktop bus or external commands.
    if (name == "brightness-up" || name == "brightness-down")
        _exit(brightness(name == "brightness-up" ? action.step : -action.step));
    if (name == "volume-up" || name == "volume-down") {
        string delta = to_string(action.step) + (name == "volume-up" ? "%+" : "%-");
        execlp("wpctl", "wpctl", "set-volume", "-l", "1.0", "@DEFAULT_AUDIO_SINK@", delta.c_str(), nullptr);
    } else if (name == "mute")
        execlp("wpctl", "wpctl", "set-mute", "@DEFAULT_AUDIO_SINK@", "toggle", nullptr);
    else if (name == "play-pause" || name == "previous" || name == "next")
        execlp("playerctl", "playerctl", name.c_str(), nullptr);
    else if (name == "launch-slack") {
        if (dispatch({"desktop:slack"}).finish() ||
            dispatch({"desktop:com.slack.Slack"}).finish() ||
            dispatch({"desktop:slack_slack"}).finish()) _exit(0);
        execlp("google-chrome", "google-chrome", "https://app.slack.com/client", nullptr);
    } else if (name.starts_with("desktop:"))
        execlp("gtk-launch", "gtk-launch", name.c_str() + 8, nullptr);
    else if (name.starts_with("https://"))
        execlp("gio", "gio", "open", name.c_str(), nullptr);
    perror("Unable to launch action");
    _exit(127);
}

bool ActionResult::finish(bool cancel) {
    if (pid <= 0) return false;
    if (cancel) kill(pid, SIGKILL);
    int status{};
    pid_t result;
    do { result = waitpid(pid, &status, 0); } while (result < 0 && errno == EINTR);
    pid = -1;
    return !cancel && result > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

int action_command(string_view binding, bool run) {
    auto action = resolve(load_config(), binding);
    if (!run || action.name == "off") {
        cout << "Preview: " << action.name << " (step " << action.step << "%)\n";
        return 0;
    }
    if (!dispatch(action).finish()) throw runtime_error("Action failed: " + action.name);
    return 0;
}
