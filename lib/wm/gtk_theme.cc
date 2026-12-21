#include "wm/gtk_theme.h"

#include <algorithm>
#include <filesystem>
#include <system_error>

namespace tiny::wm {

bool valid_gtk_theme(const std::string& name)
{
    if (name.empty() || name.size() > 128 || name[0] == '.') {
        return false;
    }
    return std::all_of(name.begin(), name.end(), [](char c) {
        return c != '/' && static_cast<unsigned char>(c) >= 0x20 && c != 0x7F;
    });
}

std::vector<std::string>
installed_gtk_themes(const std::vector<std::string>& data_dirs,
                     const char* home)
{
    std::vector<std::string> bases;
    bases.reserve(data_dirs.size() + 1);
    for (const std::string& dir : data_dirs) {
        bases.push_back(dir + "/themes");
    }
    if (home != nullptr && *home != '\0') {
        bases.push_back(std::string(home) + "/.themes");
    }
    std::vector<std::string> rv;
    for (const std::string& base : bases) {
        std::error_code ignored;
        for (const auto& entry :
             std::filesystem::directory_iterator(base, ignored)) {
            const std::string name = entry.path().filename().string();
            // the icon and the cursor themes have an index.theme too, so the
            // style sheet of GTK 3 says what is a theme of GTK
            if (valid_gtk_theme(name) &&
                std::filesystem::is_regular_file(
                        entry.path() / "gtk-3.0" / "gtk.css", ignored)) {
                rv.push_back(name);
            }
        }
    }
    std::sort(rv.begin(), rv.end());
    rv.erase(std::unique(rv.begin(), rv.end()), rv.end());
    return rv;
}

} // namespace tiny::wm
