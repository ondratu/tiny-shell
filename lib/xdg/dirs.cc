#include "xdg/dirs.h"
#include "text.h"

#include <algorithm>

namespace tiny::xdg {

namespace {

// "/usr/share/" -> "/usr/share"; a relative path is nothing
std::string absolute_dir(std::string_view dir)
{
    if (dir.empty() || dir[0] != '/') {
        return {};
    }
    std::string out;
    for (const char c : dir) {
        if (c != '/' || out.empty() || out.back() != '/') {
            out += c;
        }
    }
    if (out.size() > 1 && out.back() == '/') {
        out.pop_back();
    }
    return out;
}

} // namespace

std::vector<std::string> split_path_list(std::string_view paths)
{
    return split(paths, ':');
}

namespace {

// `user` when it is an absolute path, otherwise `$HOME/<fallback>`; empty when
// neither gives one
std::string user_dir(const char* user, const char* home, const char* fallback)
{
    if (user != nullptr && !absolute_dir(user).empty()) {
        return absolute_dir(user);
    }
    if (home != nullptr && *home != '\0') {
        return absolute_dir(std::string(home) + fallback);
    }
    return {};
}

// The user directory first (`user` when it is an absolute path, otherwise
// `$HOME/<fallback>`), then the directories of `system` without repeats
std::vector<std::string> dir_list(const char* user, const char* home,
                                  const char* fallback, const char* system,
                                  const char* default_system)
{
    std::vector<std::string> dirs;
    const auto add = [&](std::string_view dir) {
        const std::string clean = absolute_dir(dir);
        if (!clean.empty() &&
            std::find(dirs.begin(), dirs.end(), clean) == dirs.end()) {
            dirs.push_back(clean);
        }
    };

    add(user_dir(user, home, fallback));

    const std::string_view list = (system != nullptr && *system != '\0')
                                          ? std::string_view(system)
                                          : std::string_view(default_system);
    for (const auto& dir : split_path_list(list)) {
        add(dir);
    }
    return dirs;
}

} // namespace

std::string data_home_dir(const char* data_home, const char* home)
{
    return user_dir(data_home, home, "/.local/share");
}

std::vector<std::string> data_dir_list(const char* data_home,
                                       const char* data_dirs, const char* home)
{
    return dir_list(data_home, home, "/.local/share", data_dirs,
                    "/usr/local/share:/usr/share");
}

std::vector<std::string> config_dir_list(const char* config_home,
                                         const char* config_dirs,
                                         const char* home)
{
    return dir_list(config_home, home, "/.config", config_dirs, "/etc/xdg");
}

} // namespace tiny::xdg
