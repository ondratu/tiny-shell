#include "app/settings_values.h"

#include <utility>

#include "app/command_page.h"
#include "style.h"
#include "text.h"
#include "wm/dock_mode.h"

namespace tiny::app {

namespace {

//! The value of the form for `[display] off_after`: "" leaves the X server as
//! it is
std::string display_off_value(int minutes)
{
    if (minutes < 0) {
        return "";
    }
    return minutes == 0 ? "never" : std::to_string(minutes);
}

//! The value of the form for the style of the theme ("" is dark)
std::string style_value(const wm::Config& config)
{
    if (config.style_auto) {
        return "auto";
    }
    return config.style == Variant::Light ? "light" : "";
}

//! The value of a form for the look of the panel or the dock ("" is auto)
std::string look_value(Look look)
{
    return look == Look::Auto ? "" : look_name(look);
}

//! The value of a form for the place of the clock ("" is the center)
std::string clock_position_value(wm::ClockPosition position)
{
    switch (position) {
        case wm::ClockPosition::Left:
            return "left";
        case wm::ClockPosition::Right:
            return "right";
        case wm::ClockPosition::Center:
            break;
    }
    return "";
}

//! The value of a form for the first day of the week ("" is Monday)
std::string week_start_value(wm::WeekStart start)
{
    return start == wm::WeekStart::Sunday ? "sunday" : "";
}

//! The value of a form for the count of notifications ("" is auto)
std::string notification_count_value(wm::NotificationCount count)
{
    switch (count) {
        case wm::NotificationCount::Shown:
            return "always";
        case wm::NotificationCount::Hidden:
            return "never";
        case wm::NotificationCount::Auto:
            break;
    }
    return "";
}

std::string yes_no(bool value)
{
    return value ? "yes" : "no";
}

constexpr wm::XftOption xft_options[] = {
        wm::XftOption::Antialias, wm::XftOption::Hinting, wm::XftOption::Rgba};

} // namespace

SettingsForm::Values settings_values(const wm::Config& config,
                                     const wm::Monitors& monitors,
                                     const wm::KeyboardNames& keyboard,
                                     const std::vector<std::string>& data_dirs)
{
    SettingsForm::Values v;
    v.font = config.font;
    v.terminal = config.terminal_line;
    v.scale = number_text(config.scale);
    v.size = number_text(config.font_size);
    v.style = config.font_style;
    v.antialias = config.xft_antialias;
    v.hinting = config.xft_hinting;
    v.rgba = config.xft_rgba;
    v.wallpaper = wm::wallpaper_of(config, config.style, data_dirs);
    v.wallpaper_mode = config.wallpaper_mode;
    v.clock_format = config.clock_format;
    v.dock = config.dock_mode == wm::DockMode::AutoHide
                     ? ""
                     : wm::dock_mode_name(config.dock_mode);
    v.primary_monitor =
            SettingsForm::monitor_value(monitors, config.monitor_primary);
    v.secondary_monitor =
            SettingsForm::monitor_value(monitors, config.monitor_secondary);
    v.monitor_placement =
            config.monitor_placement == wm::Placement::Keep
                    ? ""
                    : wm::placement_name(config.monitor_placement);
    v.lock_delay = config.lock_delay_minutes < 0
                           ? ""
                           : std::to_string(config.lock_delay_minutes);
    v.display_off = display_off_value(config.display_off_minutes);
    v.display_dpms = yes_no(config.display_dpms);
    v.theme = style_value(config);
    v.light_from = wm::day_time_text(config.light_from);
    v.light_to = wm::day_time_text(config.light_to);
    v.panel_style = look_value(config.panel_style);
    v.dock_style = look_value(config.dock_style);
    v.dock_bar = config.dock_bar == wm::DockBar::Full
                         ? ""
                         : wm::dock_bar_name(config.dock_bar);
    v.dock_click = config.dock_click == wm::DockClick::Minimize
                           ? ""
                           : wm::dock_click_name(config.dock_click);
    v.dock_desktop = yes_no(config.dock_show_desktop);
    v.lock_style = look_value(config.lock_style);
    v.launcher_style = look_value(config.launcher_style);
    v.session_autostart = yes_no(config.session_autostart);
    v.session_confirm = yes_no(config.session_confirm);
    v.keyboard_switch = wm::keyboard_switch_of(keyboard.options);
    v.keyboard_indicator = yes_no(config.keyboard_indicator);
    v.cursor_theme = config.cursor_theme;
    v.cursor_size =
            config.cursor_size > 0 ? std::to_string(config.cursor_size) : "";
    v.system_tray = yes_no(config.system_tray);
    v.applications_menu = yes_no(config.applications_menu);
    v.lock_before_sleep = yes_no(config.lock_before_sleep);
    v.xsettings = yes_no(config.xsettings);
    v.gtk_theme = config.gtk_theme;
    v.gtk_theme_dark = config.gtk_theme_dark;
    v.hot_corner = config.hot_corner;
    v.clock_position = clock_position_value(config.clock_position);
    v.week_start = week_start_value(config.week_start);
    v.notifications = notification_count_value(config.notification_count);
    return with_commands(std::move(v), config);
}

std::optional<wm::KeyboardNames> keyboard_of_config(const wm::Config& config)
{
    if (config.keyboard_layout.empty()) {
        return std::nullopt;
    }
    return wm::KeyboardNames{config.keyboard_layout, config.keyboard_variant,
                             config.keyboard_options};
}

const std::string& xft_value(const SettingsForm::Values& values,
                             wm::XftOption option)
{
    switch (option) {
        case wm::XftOption::Antialias:
            return values.antialias;
        case wm::XftOption::Hinting:
            return values.hinting;
        case wm::XftOption::Rgba:
            break;
    }
    return values.rgba;
}

SettingsChanges settings_changes(const SettingsForm::Values& initial,
                                 const SettingsForm::Values& after,
                                 const KeyboardChoice& keyboard)
{
    const SettingsForm::Values& v = after;
    using Member = std::string SettingsForm::Values::*;
    SettingsChanges rv;
    std::vector<wm::IniValue>& changed = rv.values;
    const auto differs = [&](Member member) {
        return v.*member != initial.*member;
    };
    // `when_empty` is what the first choice of the form ("") is called in the
    // file
    const auto put = [&](Member member, const char* section, const char* key,
                         const char* when_empty = nullptr) {
        if (differs(member)) {
            changed.push_back({section, key,
                               (v.*member).empty() && when_empty != nullptr
                                       ? when_empty
                                       : v.*member});
        }
    };

    put(&SettingsForm::Values::font, "theme", "font");
    put(&SettingsForm::Values::scale, "display", "scale");
    put(&SettingsForm::Values::size, "theme", "font_size");
    put(&SettingsForm::Values::style, "theme", "font_style");
    for (const wm::XftOption option : xft_options) {
        if (xft_value(v, option) != xft_value(initial, option)) {
            changed.push_back(
                    {"xft", wm::xft_key(option), xft_value(v, option)});
        }
    }
    put(&SettingsForm::Values::terminal, "commands", "terminal");
    rv.wallpaper = differs(&SettingsForm::Values::wallpaper) ||
                   differs(&SettingsForm::Values::wallpaper_mode);
    put(&SettingsForm::Values::wallpaper, "wallpaper", "file");
    put(&SettingsForm::Values::wallpaper_mode, "wallpaper", "mode");
    put(&SettingsForm::Values::clock_format, "panel", "clock_format");
    put(&SettingsForm::Values::clock_position, "panel", "clock_position",
        "center");
    put(&SettingsForm::Values::week_start, "panel", "week_start", "monday");
    put(&SettingsForm::Values::notifications, "panel", "notifications", "auto");
    put(&SettingsForm::Values::dock, "dock", "mode", "autohide");
    put(&SettingsForm::Values::theme, "theme", "style", "dark");
    put(&SettingsForm::Values::light_from, "theme", "light_from");
    put(&SettingsForm::Values::light_to, "theme", "light_to");
    put(&SettingsForm::Values::panel_style, "panel", "style", "auto");
    put(&SettingsForm::Values::dock_style, "dock", "style", "auto");
    put(&SettingsForm::Values::dock_bar, "dock", "bar", "full");
    put(&SettingsForm::Values::dock_click, "dock", "click_active", "minimize");
    put(&SettingsForm::Values::dock_desktop, "dock", "show_desktop");
    put(&SettingsForm::Values::launcher_style, "launcher", "style", "auto");
    put(&SettingsForm::Values::lock_style, "lock", "style", "auto");
    put(&SettingsForm::Values::lock_delay, "lock", "delay", "never");
    put(&SettingsForm::Values::display_off, "display", "off_after");
    put(&SettingsForm::Values::display_dpms, "display", "dpms");
    put(&SettingsForm::Values::session_autostart, "session", "autostart");
    put(&SettingsForm::Values::session_confirm, "session", "confirm");

    const bool layouts_changed =
            keyboard.layout != keyboard.initial_layout ||
            keyboard.variant != keyboard.initial_variant ||
            differs(&SettingsForm::Values::keyboard_switch);
    const bool indicator_changed =
            differs(&SettingsForm::Values::keyboard_indicator);
    rv.keyboard = layouts_changed || indicator_changed;
    if (layouts_changed) {
        // the other options of the file stay, the switch is replaced
        changed.push_back({"keyboard", "layout", keyboard.layout});
        changed.push_back({"keyboard", "variant", keyboard.variant});
        changed.push_back({"keyboard", "options",
                           wm::keyboard_options_with_switch(
                                   keyboard.options, v.keyboard_switch)});
    }
    put(&SettingsForm::Values::keyboard_indicator, "keyboard", "indicator");

    rv.cursor = differs(&SettingsForm::Values::cursor_theme) ||
                differs(&SettingsForm::Values::cursor_size);
    put(&SettingsForm::Values::cursor_theme, "theme", "cursor_theme");
    put(&SettingsForm::Values::cursor_size, "theme", "cursor_size", "0");
    put(&SettingsForm::Values::primary_monitor, "monitors", "primary", "auto");
    put(&SettingsForm::Values::secondary_monitor, "monitors", "secondary",
        "auto");
    put(&SettingsForm::Values::monitor_placement, "monitors", "placement",
        "keep");
    put(&SettingsForm::Values::system_tray, "panel", "system_tray");
    put(&SettingsForm::Values::applications_menu, "panel", "applications_menu");
    put(&SettingsForm::Values::lock_before_sleep, "lock", "before_sleep");
    put(&SettingsForm::Values::xsettings, "theme", "xsettings");
    put(&SettingsForm::Values::gtk_theme, "theme", "gtk_theme");
    put(&SettingsForm::Values::gtk_theme_dark, "theme", "gtk_theme_dark");
    put(&SettingsForm::Values::hot_corner, "desktop", "hot_corner", "off");

    std::vector<wm::IniValue> commands = command_changes(initial, v);
    // the shell can follow these while it runs
    rv.switches = !commands.empty() ||
                  differs(&SettingsForm::Values::system_tray) ||
                  differs(&SettingsForm::Values::applications_menu) ||
                  differs(&SettingsForm::Values::lock_before_sleep) ||
                  differs(&SettingsForm::Values::xsettings) ||
                  differs(&SettingsForm::Values::gtk_theme) ||
                  differs(&SettingsForm::Values::gtk_theme_dark) ||
                  differs(&SettingsForm::Values::hot_corner) ||
                  differs(&SettingsForm::Values::clock_format) ||
                  differs(&SettingsForm::Values::clock_position) ||
                  differs(&SettingsForm::Values::week_start) ||
                  differs(&SettingsForm::Values::notifications);
    for (auto& change : commands) {
        changed.push_back(std::move(change));
    }
    return rv;
}

std::vector<wm::ResourceChange> xft_changes(const SettingsForm::Values& initial,
                                            const SettingsForm::Values& after)
{
    const SettingsForm::Values& v = after;
    std::vector<wm::ResourceChange> changes;
    for (const wm::XftOption option : xft_options) {
        if (xft_value(v, option) != xft_value(initial, option)) {
            for (auto& c : wm::xft_resources(option, xft_value(v, option))) {
                changes.push_back(std::move(c));
            }
        }
    }
    return changes;
}

std::vector<SettingsForm::Program>
autostart_programs(const std::vector<xdg::AutostartItem>& items)
{
    std::vector<SettingsForm::Program> programs;
    for (const xdg::AutostartItem& item : items) {
        const bool skipped = item.state == xdg::AutostartItem::State::Skipped;
        programs.push_back(
                {item.app.id, item.name.empty() ? item.app.id : item.name,
                 item.system, item.state == xdg::AutostartItem::State::On,
                 skipped ? item.reason : ""});
    }
    return programs;
}

bool save_autostart(const std::string& user_config_dir,
                    const std::vector<xdg::AutostartItem>& items,
                    const std::vector<SettingsForm::Program>& programs,
                    std::string& why)
{
    for (size_t i = 0; i < programs.size() && i < items.size(); ++i) {
        const bool was = items[i].state == xdg::AutostartItem::State::On;
        if (programs[i].enabled != was &&
            !xdg::set_autostart_enabled(user_config_dir, items[i],
                                        programs[i].enabled)) {
            why = "can't write " + programs[i].id + " in " + user_config_dir +
                  "/autostart.";
            return false;
        }
    }
    return true;
}

} // namespace tiny::app
