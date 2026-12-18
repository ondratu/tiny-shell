#include "wm/xresources.h"

#include <X11/Xatom.h>
#include <X11/Xresource.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "ini.h"

namespace tiny::wm {

namespace {

//! The database of resources that `publish_resources` gave to the connection
XrmDatabase published_database = nullptr;

} // namespace

std::string merge_resources(const std::string& current,
                            const std::vector<ResourceChange>& changes)
{
    std::string rv;
    std::string_view rest = current;
    while (!rest.empty()) {
        const auto end = rest.find('\n');
        const std::string_view line = rest.substr(0, end);
        rest.remove_prefix(end == std::string_view::npos ? rest.size()
                                                         : end + 1);
        const std::string name(trim(line.substr(0, line.find(':'))));
        const bool replaced = line.find(':') != std::string_view::npos &&
                              std::any_of(changes.begin(), changes.end(),
                                          [&](const ResourceChange& c) {
                                              return c.name == name;
                                          });
        if (!replaced) {
            rv.append(line).push_back('\n');
        }
    }
    for (const ResourceChange& c : changes) {
        if (!c.value.empty()) {
            rv += c.name + ":\t" + c.value + "\n";
        }
    }
    return rv;
}

std::vector<ResourceChange> xft_resources(XftOption option,
                                          const std::string& value)
{
    switch (option) {
        case XftOption::Antialias: {
            std::string number; // not set removes the resource
            if (value == "yes" || value == "no") {
                number = value == "yes" ? "1" : "0";
            }
            return {{"Xft.antialias", number}};
        }
        case XftOption::Hinting: {
            std::string on; // not set removes both resources
            std::string style;
            if (!value.empty()) {
                on = value == "none" ? "0" : "1";
                style = "hint" + value;
            }
            return {{"Xft.hinting", on}, {"Xft.hintstyle", style}};
        }
        case XftOption::Rgba:
            break;
    }
    return {{"Xft.rgba", value}};
}

std::vector<ResourceChange> xft_reload_changes(const Config& before,
                                               const Config& now)
{
    if (before.xft_antialias == now.xft_antialias &&
        before.xft_hinting == now.xft_hinting &&
        before.xft_rgba == now.xft_rgba) {
        return {};
    }
    std::vector<ResourceChange> changes = xft_resources(now);
    const std::string* const was[] = {&before.xft_antialias,
                                      &before.xft_hinting, &before.xft_rgba};
    const std::string* const is[] = {&now.xft_antialias, &now.xft_hinting,
                                     &now.xft_rgba};
    for (const auto option :
         {XftOption::Antialias, XftOption::Hinting, XftOption::Rgba}) {
        const auto i = static_cast<size_t>(option);
        if (is[i]->empty() && !was[i]->empty()) {
            for (auto& change : xft_resources(option, "")) {
                changes.push_back(std::move(change));
            }
        }
    }
    return changes;
}

std::vector<ResourceChange> xft_resources(const Config& config)
{
    std::vector<ResourceChange> rv;
    const std::string* const values[] = {&config.xft_antialias,
                                         &config.xft_hinting, &config.xft_rgba};
    for (const XftOption option :
         {XftOption::Antialias, XftOption::Hinting, XftOption::Rgba}) {
        const std::string& value = *values[static_cast<size_t>(option)];
        if (!value.empty()) {
            for (auto& change : xft_resources(option, value)) {
                rv.push_back(std::move(change));
            }
        }
    }
    return rv;
}

std::vector<ResourceChange> dpi_resources(double scale)
{
    return {{"Xft.dpi", std::to_string(std::lround(96 * scale))}};
}

double xft_dpi(::Display* display, double fallback)
{
    const char* text = XGetDefault(display, "Xft", "dpi");
    if (text == nullptr) {
        return fallback;
    }
    char* end = nullptr;
    const double dpi = strtod(text, &end);
    return end != text && *end == '\0' && dpi >= 1 && dpi <= 1000 ? dpi
                                                                  : fallback;
}

bool publish_resources(::Display* display,
                       const std::vector<ResourceChange>& changes)
{
    // xrdb and the display keep the resources on the first screen
    const ::Window root = RootWindow(display, 0);
    std::string current;
    Atom type = None;
    int format = 0;
    unsigned long count = 0;
    unsigned long left = 0;
    unsigned char* data = nullptr;
    if (XGetWindowProperty(display, root, XA_RESOURCE_MANAGER, 0, 1L << 20,
                           False, XA_STRING, &type, &format, &count, &left,
                           &data) != Success) {
        return false; // not read, so what is there is not known
    }
    if (data != nullptr) {
        if (type == XA_STRING && format == 8) {
            current.assign(reinterpret_cast<const char*>(data), count);
        }
        XFree(data);
    }
    if (left != 0) {
        return false; // too long to keep whole, better not to cut it
    }
    const std::string merged = merge_resources(current, changes);
    XChangeProperty(display, root, XA_RESOURCE_MANAGER, XA_STRING, 8,
                    PropModeReplace,
                    reinterpret_cast<const unsigned char*>(merged.data()),
                    static_cast<int>(merged.size()));
    XSync(display, False);
    // Xlib read the resources when the connection was opened and Xft asks
    // that copy, so give the program its own connection the new text too
    XrmInitialize();
    XrmDatabase old = XrmGetDatabase(display);
    published_database = XrmGetStringDatabase(merged.c_str());
    XrmSetDatabase(display, published_database);
    if (old != nullptr) {
        XrmDestroyDatabase(old); // XrmSetDatabase does not free it
    }
    return true;
}

void release_resources(::Display* display)
{
    // only the database that publish_resources made: Xlib frees the one that
    // it read itself, but not a database that was set to the connection
    if (published_database != nullptr &&
        XrmGetDatabase(display) == published_database) {
        XrmSetDatabase(display, nullptr);
        XrmDestroyDatabase(published_database);
    }
    published_database = nullptr;
}

} // namespace tiny::wm
