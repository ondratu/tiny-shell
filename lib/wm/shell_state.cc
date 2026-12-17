#include "wm/shell_state.h"

#include <unistd.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "ini.h"

namespace tiny::wm {

std::string state_file(const char* state_home, const char* home)
{
    const auto absolute = [](const char* dir) {
        return dir != nullptr && dir[0] == '/';
    };
    std::string dir;
    if (absolute(state_home)) {
        dir = state_home;
    } else if (absolute(home)) {
        dir = std::string(home) + "/.local/state";
    } else {
        return {};
    }
    return dir + (dir.back() == '/' ? "" : "/") + "tiny-shell/state.ini";
}

ShellState read_state(const std::string& file)
{
    ShellState state;
    const std::ifstream in(file);
    if (!in) {
        return state;
    }
    std::stringstream text;
    text << in.rdbuf();
    Ini ini;
    ini.parse(text.str());
    state.notifications_quiet =
            ini.get("notifications", "quiet").value_or("no") == "yes";
    return state;
}

bool write_state(const std::string& file, const ShellState& state)
{
    const auto slash = file.rfind('/');
    if (slash == std::string::npos) {
        return false;
    }
    // the directory and the ones above it that are missing
    std::error_code error;
    std::filesystem::create_directories(file.substr(0, slash), error);
    if (error) {
        return false;
    }
    Ini ini;
    ini.set("notifications", "quiet", state.notifications_quiet ? "yes" : "no");
    // a temporary file and a rename, so a failure leaves the old file
    const std::string temporary =
            file + "." + std::to_string(getpid()) + ".tmp";
    {
        std::ofstream out(temporary);
        out << ini.dump();
        out.flush();
        if (!out) {
            std::remove(temporary.c_str());
            return false;
        }
    }
    if (std::rename(temporary.c_str(), file.c_str()) != 0) {
        std::remove(temporary.c_str());
        return false;
    }
    return true;
}

} // namespace tiny::wm
