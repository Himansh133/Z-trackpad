#include "actions.hpp"
#include <cassert>
#include <chrono>
#include <fstream>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>

using namespace std;
using namespace chrono;

int main() {
    auto defaults = parse_config("");
    assert(resolve(defaults, "bottom_left").name == "mute");
    assert(!defaults.top_enabled);
    auto custom = parse_config("step = 8\ntop_left = 'desktop:code.desktop'\ntop_enabled = true");
    assert(custom.step == 8 && custom.top_enabled);
    assert(resolve(custom, "top_left").name == "desktop:code.desktop");
    for (auto invalid : {"step = 0", "step = 101", "step = 1.5", "step = true", "bad = 1",
                         "top_enabled = 2", "top_left = 'file:///tmp/a'", "top_right = 'desktop:--help'",
                         "bottom_left = 'shell:run'", "top_left = 'https://'", "top_left = 2"}) {
        bool caught = false;
        try { parse_config(invalid); } catch (const exception&) { caught = true; }
        assert(caught);
    }
    assert(brightness_target(3, -10) == 1);
    assert(brightness_target(96, 10) == 100);
    assert(brightness_target(42, 5) == 47);
    char dir[] = "/tmp/trackpad-actions-XXXXXX";
    assert(mkdtemp(dir));
    setenv("PATH", dir, 1);
    assert(!dispatch({"mute"}).finish());
    auto fake = [&](string name, string body) {
        string path = string(dir) + "/" + name;
        ofstream(path) << "#!/bin/sh\n" << body << '\n';
        assert(chmod(path.c_str(), 0700) == 0);
    };
    fake("wpctl", "test \"$*\" = 'set-volume -l 1.0 @DEFAULT_AUDIO_SINK@ 8%+'");
    assert(dispatch(resolve(custom, "volume-up")).finish());
    fake("wpctl", "test \"$*\" = 'set-mute @DEFAULT_AUDIO_SINK@ toggle'");
    assert(dispatch(resolve(defaults, "bottom_left")).finish());
    fake("playerctl", "test \"$1\" = play-pause");
    assert(dispatch(resolve(defaults, "bottom_right")).finish());
    fake("gio", "test \"$1\" = open && test \"$2\" = https://claude.ai");
    assert(dispatch(resolve(defaults, "top_left")).finish());
    fake("gtk-launch", "test \"$1\" = slack");
    assert(dispatch({"launch-slack"}).finish());
    fake("gtk-launch", "exit 1");
    fake("google-chrome", "test \"$*\" = https://app.slack.com/client");
    assert(dispatch({"launch-slack"}).finish());
    fake("gtk-launch", "exec /bin/sleep 5");
    auto start = steady_clock::now();
    auto task = dispatch(resolve(custom, "top_left"));
    assert(task.pid > 0 && steady_clock::now() - start < 1s);
    assert(!task.finish(true));
    assert(steady_clock::now() - start < 2s);
    for (auto tool : {"wpctl", "playerctl", "gio", "gtk-launch", "google-chrome"})
        unlink((string(dir) + "/" + tool).c_str());
    rmdir(dir);
}
