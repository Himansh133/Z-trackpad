#include "feedback.hpp"
#include "hud.hpp"
#include <poll.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <systemd/sd-bus.h>
#include <unistd.h>

using namespace std;
using namespace chrono;

string level_title(bool volume, int before, int current, bool muted) {
    string label = volume ? (muted ? "Volume (muted)" : "Volume") : "Brightness";
    int change = current - before;
    return label + "   " + to_string(current) + "%   (" +
           (change > 0 ? "+" : "") + to_string(change) + ")";
}

namespace {
struct Request {
    int64_t gesture;
    int64_t sent;
    int delta;
    bool volume;
};

int64_t now_ms() {
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

int read_level(sd_bus* bus, bool volume, bool& muted) {
    if (!volume) {
        int level = -1;
        if (sd_bus_get_property_trivial(bus, "org.gnome.SettingsDaemon.Power",
            "/org/gnome/SettingsDaemon/Power", "org.gnome.SettingsDaemon.Power.Screen",
            "Brightness", nullptr, 'i', &level) < 0) return -1;
        return level >= 0 && level <= 100 ? level : -1;
    }
    FILE* stream = popen("LC_ALL=C wpctl get-volume @DEFAULT_AUDIO_SINK@", "r");
    if (!stream) return -1;
    char line[128]{};
    bool read = fgets(line, sizeof(line), stream);
    double level{};
    if (pclose(stream) || !read || sscanf(line, "Volume: %lf", &level) != 1 ||
        !isfinite(level) || level < 0) return -1;
    muted = string_view(line).find("[MUTED]") != string_view::npos;
    return static_cast<int>(round(min(1.0, level) * 100));
}

void banner(Hud& hud, sd_bus* bus, uint32_t& id, bool volume, int before, int current, bool muted) {
    string title = level_title(volume, before, current, muted);
    cout << title << endl;
    if (hud.show(volume, current, muted)) return;
    const char* icon = !volume ? "display-brightness-symbolic" :
        muted || !current ? "audio-volume-muted-symbolic" :
        current < 34 ? "audio-volume-low-symbolic" :
        current < 67 ? "audio-volume-medium-symbolic" : "audio-volume-high-symbolic";
    sd_bus_message* reply = nullptr;
    int rc = sd_bus_call_method(bus, "org.freedesktop.Notifications",
        "/org/freedesktop/Notifications", "org.freedesktop.Notifications",
        "Notify", nullptr, &reply, "susssasa{sv}i", "Trackpad", id, icon,
        volume ? "Volume" : "Brightness", "", 0, 3, "transient", "b", 1,
        "suppress-sound", "b", 1, "value", "i", current, 1600);
    if (rc < 0 || sd_bus_message_read(reply, "u", &id) <= 0) {
        id = 0;
        cerr << "Desktop banner unavailable. Check the terminal level.\n";
    }
    sd_bus_message_unref(reply);
}

int worker(int fd) {
    sd_bus* raw = nullptr;
    if (sd_bus_open_user(&raw) < 0) return 1;
    unique_ptr<sd_bus, decltype(&sd_bus_unref)> bus(raw, sd_bus_unref);
    sd_bus_set_method_call_timeout(raw, 500000);
    uint32_t id = 0;
    int64_t previous = -1;
    int baseline = 0;
    Request r{};
    Hud hud;
    pollfd events{fd, POLLIN, 0};
    int delay = -1;
    for (;;) {
        int ready = poll(&events, 1, delay);
        if (ready < 0 && errno == EINTR) continue;
        if (ready == 0) {
            hud.hide();
            delay = -1;
            continue;
        }
        if (ready < 0 || (events.revents & ~POLLIN) ||
            recv(fd, &r, sizeof(r), 0) != sizeof(r)) break;
        if (now_ms() - r.sent > 250) continue;
        bool muted = false;
        int before = read_level(raw, r.volume, muted);
        if (before < 0 || now_ms() - r.sent > 250) {
            cerr << "Could not read the current level in time.\n";
            continue;
        }
        if (previous != r.gesture) {
            baseline = before;
            previous = r.gesture;
        }
        string name = r.volume ? "volume-" : "brightness-";
        if (!dispatch({name + (r.delta > 0 ? "up" : "down"), abs(r.delta)}).finish()) {
            cerr << "Level change failed.\n";
            continue;
        }
        int after = read_level(raw, r.volume, muted);
        for (int i = 0; i < 4 && after == before; ++i) {
            usleep(15000);
            after = read_level(raw, r.volume, muted);
        }
        if (after >= 0) {
            banner(hud, raw, id, r.volume, baseline, after, muted);
            delay = 1350;
        }
        else cerr << "Could not verify level after change.\n";
    }
    return 0;
}
}

// Keep audio commands and desktop round trips outside the passive reader.
SliderWorker::SliderWorker() {
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair))
        throw runtime_error("Cannot create slider channel.");
    auto parent = getpid();
    pid = fork();
    if (pid == 0) {
        close(pair[0]);
        if (prctl(PR_SET_PDEATHSIG, SIGTERM) || getppid() != parent) _exit(1);
        _exit(worker(pair[1]));
    }
    close(pair[1]);
    if (pid < 0) {
        close(pair[0]);
        throw runtime_error("Cannot start slider worker.");
    }
    fd = pair[0];
}

SliderWorker::~SliderWorker() {
    close(fd);
    kill(pid, SIGTERM);
    while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
}

void SliderWorker::submit(const Action& action, int64_t gesture) {
    Request r{gesture, now_ms(), action.name.ends_with("-up") ? action.step : -action.step,
              action.name.starts_with("volume-")};
    if (send(fd, &r, sizeof(r), MSG_NOSIGNAL | MSG_DONTWAIT) != sizeof(r))
        throw runtime_error("Slider worker unavailable. Stop and restart manually.");
}
