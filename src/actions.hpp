#pragma once
#include <array>
#include <string>
#include <string_view>
#include <sys/types.h>

struct Action {
    std::string name;
    int step = 5;
};
struct Config {
    int step = 5;
    std::array<std::string, 4> corners{"https://claude.ai", "https://chatgpt.com", "mute", "play-pause"};
    std::array<std::string, 3> top{"previous", "play-pause", "next"};
    bool top_enabled = false;
};
Config parse_config(std::string_view text);
Config load_config();
Action resolve(const Config& config, std::string_view binding);
int brightness_target(int current, int delta);
struct ActionResult {
    pid_t pid;
    bool finish(bool cancel = false);
};
ActionResult dispatch(const Action& action);
int action_command(std::string_view binding, bool run);
