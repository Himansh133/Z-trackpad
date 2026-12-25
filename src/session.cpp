#include "session.hpp"

#include <cstdlib>
#include <stdexcept>
#include <systemd/sd-bus.h>
#include <systemd/sd-login.h>
#include <unistd.h>

using namespace std;

namespace {
constexpr auto login = "org.freedesktop.login1";
constexpr auto session = "org.freedesktop.login1.Session";

int mark(sd_bus_message*, void* data, sd_bus_error*) {
    *static_cast<bool*>(data) = true;
    return 0;
}
}

Session::Session() : bus(nullptr, [](sd_bus* b) { sd_bus_unref(b); }) {
    sd_bus* raw = nullptr;
    if (sd_bus_open_system(&raw) < 0) throw runtime_error("System bus unavailable.");
    bus.reset(raw);

    char* display = nullptr;
    if (sd_uid_get_display(getuid(), &display) < 0)
        throw runtime_error("No graphical login session.");
    unique_ptr<char, decltype(&free)> id(display, free);
    sd_bus_message* reply = nullptr;
    if (sd_bus_call_method(raw, login, "/org/freedesktop/login1",
                           "org.freedesktop.login1.Manager", "GetSession", nullptr,
                           &reply, "s", id.get()) < 0)
        throw runtime_error("Cannot resolve login session.");
    unique_ptr<sd_bus_message, decltype(&sd_bus_message_unref)> msg(reply, sd_bus_message_unref);
    const char* object = nullptr;
    if (sd_bus_message_read(reply, "o", &object) <= 0)
        throw runtime_error("Invalid login session.");
    path = object;
    const string removed = string("type='signal',sender='org.freedesktop.login1',")
        + "interface='org.freedesktop.login1.Manager',member='SessionRemoved',arg0='"
        + id.get() + "'";
    if (sd_bus_add_match(raw, nullptr, removed.c_str(), mark, &stopped) < 0 ||
        sd_bus_add_match(raw, nullptr,
            "type='signal',sender='org.freedesktop.DBus',interface='org.freedesktop.DBus',"
            "member='NameOwnerChanged',arg0='org.freedesktop.login1'", mark, &stopped) < 0 ||
        sd_bus_match_signal(raw, nullptr, login, object, "org.freedesktop.DBus.Properties",
                            "PropertiesChanged", mark, &changed) < 0 ||
        sd_bus_match_signal(raw, nullptr, login, object, session, "Lock", mark, &stopped) < 0 ||
        sd_bus_match_signal(raw, nullptr, login, "/org/freedesktop/login1",
                            "org.freedesktop.login1.Manager", "PrepareForSleep", mark, &stopped) < 0 ||
        fd() < 0 || !active())
        throw runtime_error("Cannot verify an active, unlocked desktop.");
}

int Session::fd() const { return sd_bus_get_fd(bus.get()); }

bool Session::active() {
    for (;;) {
        int result = sd_bus_process(bus.get(), nullptr);
        if (result < 0 || stopped) return false;
        if (!result) break;
    }
    if (!changed) return true;
    changed = false;
    int current = 0, locked = 1;
    return sd_bus_get_property_trivial(bus.get(), login, path.c_str(), session, "Active",
                                       nullptr, 'b', &current) >= 0 && current &&
           sd_bus_get_property_trivial(bus.get(), login, path.c_str(), session, "LockedHint",
                                       nullptr, 'b', &locked) >= 0 && !locked;
}
