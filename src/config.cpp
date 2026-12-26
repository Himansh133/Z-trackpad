#include "actions.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <toml++/toml.hpp>

using namespace std;

namespace {
constexpr array<string_view, 7> keys{"top_left", "top_right", "bottom_left", "bottom_right",
                                     "top_previous", "top_middle", "top_next"};

bool valid(string_view name) {
    for (auto key : {"volume-up", "volume-down", "brightness-up", "brightness-down",
                     "mute", "previous", "next", "play-pause", "off"})
        if (name == key) return true;
    if (name.starts_with("desktop:")) {
        auto desktop = name.substr(8);
        return !desktop.empty() && isalnum(static_cast<unsigned char>(desktop.front())) &&
            ranges::all_of(desktop, [](unsigned char c) { return isalnum(c) || c == '-' || c == '_' || c == '.'; });
    }
    return name.starts_with("https://") && name.size() > 8 &&
        name.find_first_of("/?#", 8) != 8 &&
        ranges::none_of(name, [](unsigned char c) { return c <= 32 || c == 127; });
}
}

Config parse_config(string_view text) {
    Config config;
    for (const auto& [key, node] : toml::parse(text)) {
        if (key == "step" && node.is_integer()) {
            auto value = node.as_integer()->get();
            if (value < 1 || value > 20) throw runtime_error("step must be 1–20.");
            config.step = static_cast<int>(value);
        } else if (key == "top_enabled" && node.is_boolean()) {
            config.top_enabled = node.as_boolean()->get();
        } else {
            auto found = ranges::find(keys, key.str());
            auto name = node.value<string>();
            if (found == keys.end() || !name || !valid(*name))
                throw runtime_error("Invalid trackpad setting: " + string(key.str()));
            auto index = found - keys.begin();
            (index < 4 ? config.corners[index] : config.top[index - 4]) = *name;
        }
    }
    return config;
}

Config load_config() {
    const char* base = getenv("XDG_CONFIG_HOME");
    const char* home = getenv("HOME");
    filesystem::path dir;
    if (base && *base == '/') dir = base;
    else if (home && *home) dir = filesystem::path(home) / ".config";
    else return {};
    auto path = dir / "trackpad/config.toml";
    if (!filesystem::exists(path)) return {};
    if (!filesystem::is_regular_file(path) || filesystem::file_size(path) > 65536)
        throw runtime_error("Expected a small regular config file.");
    ifstream file(path);
    if (!file) throw runtime_error("Cannot read " + path.string());
    return parse_config(string(istreambuf_iterator<char>(file), {}));
}

Action resolve(const Config& config, string_view binding) {
    auto it = ranges::find(keys, binding);
    if (it != keys.end()) {
        auto index = it - keys.begin();
        return {index < 4 ? config.corners[index] : config.top[index - 4], config.step};
    }
    if (!valid(binding)) throw runtime_error("Unknown action: " + string(binding));
    return {string(binding), config.step};
}
