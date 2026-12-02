#include "dbus/connect.h"

#include <sys/stat.h>

#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <utility>

namespace tiny::dbus {

namespace {

constexpr const char* system_address =
        "unix:path=/var/run/dbus/system_bus_socket";

//! A value of a D-Bus address, the other characters escaped as `%XX`
std::string escaped(std::string_view value)
{
    std::string rv;
    for (const char c : value) {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                           (c >= '0' && c <= '9') || c == '-' || c == '_' ||
                           c == '/' || c == '.' || c == '\\';
        if (plain) {
            rv += c;
        } else {
            char code[4];
            std::snprintf(code, sizeof(code), "%%%02x",
                          static_cast<unsigned char>(c));
            rv += code;
        }
    }
    return rv;
}

} // namespace

std::string bus_address(BusType type, const char* address,
                        const char* runtime_dir)
{
    if (address != nullptr && *address != '\0') {
        return address;
    }
    if (type == BusType::System) {
        return system_address;
    }
    if (runtime_dir == nullptr || *runtime_dir != '/') {
        return {};
    }
    const std::string socket = std::string(runtime_dir) + "/bus";
    struct stat info = {};
    if (stat(socket.c_str(), &info) != 0 || !S_ISSOCK(info.st_mode)) {
        return {};
    }
    return "unix:path=" + escaped(socket);
}

std::unique_ptr<Bus> connect(BusType type, tiny::Timers& timers,
                             tiny::FdWatch& watches, std::string* error)
{
    const char* variable = type == BusType::Session ? "DBUS_SESSION_BUS_ADDRESS"
                                                    : "DBUS_SYSTEM_BUS_ADDRESS";
    const std::string address =
            bus_address(type, getenv(variable), getenv("XDG_RUNTIME_DIR"));
    if (address.empty()) {
        if (error != nullptr) {
            *error = std::string(variable) + " is not set";
        }
        return nullptr;
    }
    auto transport = open_transport(address, timers, watches, error);
    if (!transport) {
        return nullptr;
    }
    return std::make_unique<Bus>(std::move(transport), timers);
}

} // namespace tiny::dbus
