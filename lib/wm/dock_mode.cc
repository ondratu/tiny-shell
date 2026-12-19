#include "wm/dock_mode.h"

#include "text.h"

namespace tiny::wm {

std::optional<DockMode> parse_dock_mode(const std::string& text)
{
    const std::string name = lower(trim(text));
    if (name == "autohide" || name == "auto") {
        return DockMode::AutoHide;
    }
    if (name == "on" || name == "always") {
        return DockMode::On;
    }
    if (name == "off") {
        return DockMode::Off;
    }
    return std::nullopt;
}

const char* dock_mode_name(DockMode mode)
{
    switch (mode) {
        case DockMode::AutoHide:
            return "autohide";
        case DockMode::On:
            return "on";
        case DockMode::Off:
            break;
    }
    return "off";
}

std::optional<DockBar> parse_dock_bar(const std::string& text)
{
    const std::string name = lower(trim(text));
    if (name == "full") {
        return DockBar::Full;
    }
    if (name == "half") {
        return DockBar::Half;
    }
    if (name == "none") {
        return DockBar::Hidden;
    }
    return std::nullopt;
}

const char* dock_bar_name(DockBar bar)
{
    switch (bar) {
        case DockBar::Full:
            return "full";
        case DockBar::Half:
            return "half";
        case DockBar::Hidden:
            break;
    }
    return "none";
}

std::optional<DockClick> parse_dock_click(const std::string& text)
{
    const std::string name = lower(trim(text));
    if (name == "minimize") {
        return DockClick::Minimize;
    }
    if (name == "focus") {
        return DockClick::Focus;
    }
    return std::nullopt;
}

const char* dock_click_name(DockClick click)
{
    return click == DockClick::Minimize ? "minimize" : "focus";
}

bool overlaps(const Rect& a, const Rect& b)
{
    return a.width > 0 && a.height > 0 && b.width > 0 && b.height > 0 &&
           a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height &&
           b.y < a.y + a.height;
}

bool dock_shown(DockMode mode, bool covered, bool revealed)
{
    switch (mode) {
        case DockMode::AutoHide:
            return !covered || revealed;
        case DockMode::On:
            return true;
        case DockMode::Off:
            break;
    }
    return false;
}

} // namespace tiny::wm
