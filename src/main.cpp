#include "drawing.hpp"
#include "hud.hpp"
#include "zones.hpp"
#include "actions.hpp"
#include "mode.hpp"
#include "observer.hpp"
#include "device.hpp"
#include "service.hpp"
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string_view>
#include <unistd.h>

using namespace std;

namespace {
const char* env(const char* name, const char* fallback = "unknown") {
    const char* value = getenv(name);
    return value && *value ? value : fallback;
}

string audio_tool() {
    istringstream paths(env("PATH", ""));
    for (string dir; getline(paths, dir, ':');) {
        auto file = filesystem::path(dir) / "wpctl";
        error_code error;
        if (filesystem::is_regular_file(file, error) && access(file.c_str(), X_OK) == 0)
            return file.string();
    }
    return "wpctl not found";
}

void doctor() {
    string devices;
    error_code error;
    for (const auto& entry : filesystem::directory_iterator("/sys/class/backlight", error)) {
        if (!devices.empty()) devices += ", ";
        devices += entry.path().filename().string();
    }
    cout << "Desktop: " << env("XDG_CURRENT_DESKTOP")
              << "\nSession: " << env("XDG_SESSION_TYPE")
              << "\nAudio utility: " << audio_tool()
              << "\nBacklight devices: " << (devices.empty() ? "none detected" : devices)
              << '\n';
    auto pads = discover_touchpads();
    cout << "Touchpads: " << pads.size() << "\n";
    for (const auto& pad : pads) {
        cout << "  " << pad.name << " (" << pad.node << ")\n"
             << "  ID: " << pad.id << "\n"
             << "  Multitouch slots: " << (pad.multitouch ? "yes" : "no") << "\n"
             << "  Access: " << (pad.readable ? "readable" : "denied (see README.md)") << "\n";
    }
}
}

int main(int argc, char** argv) try {
    constexpr auto usage = "Usage: trackpad [status|stop|doctor|hud-demo|zones --demo|zones --preview [ID]|zones --sliders [ID]|zones --volume [ID]|zones --brightness [ID]|zones --confirm [ID]|draw --preview [ID]|draw --run [ID]|action NAME [--run]|observe [ID or --demo]|--help|--version]\n";
    string_view command = argc == 2 ? argv[1] : "";
    if ((argc == 3 || argc == 4) && string_view(argv[1]) == "draw") {
        string_view option = argv[2];
        if (option == "--preview" || option == "--run")
            return drawing_observe(argc == 4 ? argv[3] : "", option == "--run");
    }
    if (argc == 1) return run_service(Command::Start);
    if (argc == 3 && string_view(argv[1]) == "zones" && string_view(argv[2]) == "--demo") return zone_demo();
    if ((argc == 3 || argc == 4) && string_view(argv[1]) == "zones") {
        string_view option = argv[2];
        string_view id = argc == 4 ? argv[3] : "";
        if (option == "--preview") return zone_observe(id, ZoneMode::Preview);
        if (option == "--confirm") return zone_observe(id, ZoneMode::Confirm);
        if (option == "--sliders") return zone_observe(id, ZoneMode::Sliders);
        if (option == "--brightness") return zone_observe(id, ZoneMode::Brightness);
        if (option == "--volume") return zone_observe(id, ZoneMode::Volume);
    }
    if ((argc == 3 || (argc == 4 && string_view(argv[3]) == "--run")) && string_view(argv[1]) == "action")
        return action_command(argv[2], argc == 4);
    if ((argc == 2 || argc == 3) && string_view(argv[1]) == "observe")
        return observe(argc == 3 ? argv[2] : "");
    if (command == "hud-demo") return hud_demo();
    if (command == "status") return run_service(Command::Status);
    if (command == "stop") return run_service(Command::Stop);
    if (command == "--help") cout << usage;
    else if (command == "--version") cout << "trackpad " VERSION "\n";
    else if (command == "doctor") doctor();
    else {
        cerr << usage;
        return 2;
    }
}
catch (const exception& error) {
    cerr << error.what() << '\n';
    return 1;
}
