#pragma once

#include <memory>
#include <string>

struct sd_bus;

class Session {
    std::unique_ptr<sd_bus, void(*)(sd_bus*)> bus;
    std::string path;
    bool changed = true;
    bool stopped = false;
public:
    Session();
    Session(const Session&) = delete;
    bool active();
    int fd() const;
};
