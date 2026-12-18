#include "xdg/mime_apps.h"

#include <sys/wait.h>
#include <cerrno>
#include <cstring>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

#include "ini.h"
#include "spawn.h"

namespace tiny::xdg {

namespace {

constexpr const char* default_section = "Default Applications";
constexpr const char* added_section = "Added Associations";
constexpr const char* removed_section = "Removed Associations";

//! The ids of a value like "a.desktop;b.desktop;"
std::vector<std::string> split_ids(std::string_view value)
{
    std::vector<std::string> ids;
    size_t from = 0;
    while (from <= value.size()) {
        size_t to = value.find(';', from);
        if (to == std::string_view::npos) {
            to = value.size();
        }
        const std::string_view id = trim(value.substr(from, to - from));
        if (!id.empty()) {
            ids.emplace_back(id);
        }
        from = to + 1;
    }
    return ids;
}

std::optional<Ini> read_ini(const std::string& file)
{
    const std::ifstream in(file);
    if (!in) {
        return std::nullopt;
    }
    std::ostringstream text;
    text << in.rdbuf();
    Ini ini;
    ini.parse(text.str());
    return ini;
}

const Application* find_app(const std::vector<Application>& apps,
                            const std::string& id)
{
    const auto it = std::find_if(apps.begin(), apps.end(),
                                 [&](const auto& a) { return a.id == id; });
    return it == apps.end() ? nullptr : &*it;
}

bool lists(const Application& app, const std::string& mime)
{
    return std::find(app.entry.mime_types.begin(), app.entry.mime_types.end(),
                     mime) != app.entry.mime_types.end();
}

std::string lower(std::string_view text)
{
    std::string rv(text);
    std::transform(rv.begin(), rv.end(), rv.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return rv;
}

} // namespace

const std::vector<std::string>& default_kind_types(DefaultKind kind)
{
    static const std::vector<std::string> folders = {"inode/directory"};
    static const std::vector<std::string> browsers = {
            "x-scheme-handler/http", "x-scheme-handler/https", "text/html",
            "application/xhtml+xml"};
    static const std::vector<std::string> pictures = {
            "image/png", "image/jpeg", "image/gif",    "image/webp",
            "image/bmp", "image/tiff", "image/svg+xml"};
    switch (kind) {
        case DefaultKind::FileManager:
            return folders;
        case DefaultKind::WebBrowser:
            return browsers;
        case DefaultKind::ImageViewer:
            break;
    }
    return pictures;
}

std::vector<std::string>
mimeapps_files(const std::vector<std::string>& config_dirs,
               const std::vector<std::string>& data_dirs,
               std::string_view desktops)
{
    std::vector<std::string> names;
    size_t from = 0;
    while (from < desktops.size()) {
        size_t to = desktops.find(':', from);
        if (to == std::string_view::npos) {
            to = desktops.size();
        }
        if (to > from) {
            names.push_back(lower(desktops.substr(from, to - from)) +
                            "-mimeapps.list");
        }
        from = to + 1;
    }
    names.emplace_back("mimeapps.list");

    std::vector<std::string> files;
    const auto add = [&](const std::string& dir, const char* sub) {
        for (const std::string& name : names) {
            std::string file = dir;
            file += sub;
            file += name;
            files.push_back(std::move(file));
        }
    };
    for (const std::string& dir : config_dirs) {
        add(dir, "/");
    }
    for (const std::string& dir : data_dirs) {
        add(dir, "/applications/");
    }
    return files;
}

std::string default_application(const std::vector<std::string>& files,
                                const std::vector<Application>& apps,
                                const std::string& mime)
{
    std::vector<std::string> added;
    std::vector<std::string> removed;
    for (const std::string& file : files) {
        const std::optional<Ini> ini = read_ini(file);
        if (!ini) {
            continue;
        }
        for (const std::string& id :
             split_ids(ini->get(default_section, mime).value_or(""))) {
            if (find_app(apps, id) != nullptr) {
                return id;
            }
        }
        for (const std::string& id :
             split_ids(ini->get(added_section, mime).value_or(""))) {
            added.push_back(id);
        }
        for (const std::string& id :
             split_ids(ini->get(removed_section, mime).value_or(""))) {
            removed.push_back(id);
        }
    }
    const auto is_removed = [&](const std::string& id) {
        return std::find(removed.begin(), removed.end(), id) != removed.end();
    };
    for (const std::string& id : added) {
        if (!is_removed(id) && find_app(apps, id) != nullptr) {
            return id;
        }
    }
    for (const Application& app : apps) {
        if (lists(app, mime) && !is_removed(app.id)) {
            return app.id;
        }
    }
    return "";
}

std::vector<const Application*>
applications_for(const std::vector<Application>& apps, const std::string& mime)
{
    std::vector<const Application*> rv;
    for (const Application& app : apps) {
        if (lists(app, mime)) {
            rv.push_back(&app);
        }
    }
    return rv;
}

bool valid_desktop_id(std::string_view id)
{
    constexpr std::string_view suffix = ".desktop";
    // a leading dash would be an option of xdg-mime
    if (id.size() <= suffix.size() || id.front() == '-' ||
        id.substr(id.size() - suffix.size()) != suffix) {
        return false;
    }
    return std::none_of(id.begin(), id.end(), [](char c) {
        const auto byte = static_cast<unsigned char>(c);
        return c == '/' || c == ';' || byte <= ' ' || byte == 0x7f;
    });
}

bool set_default_application(const Application& app, DefaultKind kind,
                             const std::string& program, std::string* error)
{
    const auto fail = [&](const std::string& why) {
        if (error != nullptr) {
            *error = why;
        }
        return false;
    };
    std::vector<std::string> argv = {program, "default", app.id};
    for (const std::string& mime : default_kind_types(kind)) {
        if (lists(app, mime)) {
            argv.push_back(mime);
        }
    }
    if (argv.size() == 3 || !valid_desktop_id(app.id)) {
        return fail(app.id + " does not open this kind of files.");
    }
    const pid_t pid = spawn(argv);
    if (pid < 0) {
        return fail("can't run " + program + ": " + std::strerror(errno));
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno == EINTR) {
            continue;
        }
        // a handler of SIGCHLD has collected it already
        if (errno != ECHILD || !child_ended(pid, &status)) {
            return fail(program + " did not finish.");
        }
        break;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        return fail(program + " failed.");
    }
    return true;
}

} // namespace tiny::xdg
