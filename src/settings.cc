// tiny-settings: changes the font, the terminal, the scale and the rendering
// of text of tiny-shell.
//
// The form has a panel at the left with the sections, from what is seen to
// what the system does: Appearance (the style of the theme, the looks of the
// panel and the dock, the scale, the wallpaper and how it covers the screen,
// the pointer), Fonts (the font, its size and style, and the antialiasing,
// hinting and subpixel order of the text of the programs), Panel & Dock (the
// mode of the dock, the format of the clock and the icons of programs),
// Displays (the primary and the secondary monitor, where the secondary one is,
// and the numbers on the monitors), Keyboard (the layouts and the key that
// switches them, and a list of the shortcuts), Power (when the display is
// switched off, and a page with the commands of the main menu), Applications (the terminal and whether GTK and Qt get the
// theme), Session (the autostart programs and the question before the logout),
// Security (when the screen is locked) and Plugins. A field of Keyboard, Power,
// Session, Security and Plugins may have a note under it
// in small letters that says what it does. The choices
// go through their values with the arrows, Space and a click; a field has a
// cursor (the arrows, Home, End, Delete and the pointer move it). Ctrl+Page
// Down and Ctrl+Page Up go through the sections. What has a page of its own
// (the layouts and shortcuts of the keyboard, the commands, the programs of the
// autostart, the plugins) shows a summary of it and a button that opens it.
// The button next to the font opens a list of the fonts of
// the system (type to search it) with the size and the style of the font and
// a preview of a text in them. Save writes the values to the configuration
// file of the user (never the global one) and closes the program; tiny-shell
// reads the file when it starts, so a change is seen after the next login; for
// the keyboard, the plugins, the pointer, the icons of programs, the lock
// before a sleep, the theme of GTK and Qt and the commands of the main menu the
// shell is asked to read it at once. The rendering of text is also put into the X resources (Xft.*) at once,
// so the programs that start later use it. Escape and Cancel close the program
// without writing.
//
// The text is drawn by Xft into a pixmap that is copied to the window, so the
// window does not flicker. What can be decided without X (the fields, the
// list, the keys) is in SettingsForm.

#include <X11/Xft/Xft.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>

#include <algorithm>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "clipboard.h"
#include "display.h"
#include "spawn.h"
#include "entry.h"
#include "plugin/host.h"
#include "app/app_colors.h"
#include "app/command_page.h"
#include "app/plugin_list.h"
#include "app/settings_form.h"
#include "app/wallpaper.h"
#include "text.h"
#include "text_field.h"
#include "style.h"
#include "wm/config.h"
#include "wm/cursor_theme.h"
#include "wm/keyboard.h"
#include "wm/reload.h"
#include "wm/symbolic_icons.h"
#include "wm/xresources.h"
#include "x_util.h"
#include "xdg/application_index.h"
#include "xdg/autostart.h"
#include "xdg/dirs.h"
#include "xdg/font_list.h"
#include "xdg/mime_apps.h"
#include "xft_window.h"

namespace {

//! What the form has for `[display] off_after`: "" leaves the X server as it
//! is
std::string display_off_value(int minutes)
{
    if (minutes < 0) {
        return "";
    }
    return minutes == 0 ? "never" : std::to_string(minutes);
}

using tiny::app::SettingsForm;

constexpr const char* title = "Settings";

//! More fonts than this are closed and opened again when they are needed
constexpr size_t font_cache_limit = 64;

//! The initial height of the window, at the scale 1
constexpr int start_height = 600;
constexpr int start_width = 560;

constexpr const char* hint =
        "Applies after login; the text options in new programs at once.";

constexpr tiny::wm::XftOption xft_options[] = {tiny::wm::XftOption::Antialias,
                                               tiny::wm::XftOption::Hinting,
                                               tiny::wm::XftOption::Rgba};

//! The value of an option of `[xft]` in the form
const std::string& xft_value(const SettingsForm::Values& v,
                             tiny::wm::XftOption option)
{
    switch (option) {
        case tiny::wm::XftOption::Antialias:
            return v.antialias;
        case tiny::wm::XftOption::Hinting:
            return v.hinting;
        case tiny::wm::XftOption::Rgba:
            break;
    }
    return v.rgba;
}

//! The value of the form for `[theme] style`
std::string style_value(const tiny::wm::Config& config)
{
    if (config.style_auto) {
        return "auto";
    }
    return config.style == tiny::Variant::Light ? "light" : "";
}

//! The value of a form for the look of the panel or the dock ("" is auto)
std::string look_value(tiny::Look look)
{
    return look == tiny::Look::Auto ? "" : tiny::look_name(look);
}

//! The value of a form for the place of the clock ("" is the center)
std::string clock_position_value(tiny::wm::ClockPosition position)
{
    switch (position) {
        case tiny::wm::ClockPosition::Left:
            return "left";
        case tiny::wm::ClockPosition::Right:
            return "right";
        case tiny::wm::ClockPosition::Center:
            break;
    }
    return "";
}

//! The value of a form for the first day of the week ("" is Monday)
std::string week_start_value(tiny::wm::WeekStart start)
{
    return start == tiny::wm::WeekStart::Sunday ? "sunday" : "";
}

//! The value of a form for the count of notifications ("" is auto)
std::string notification_count_value(tiny::wm::NotificationCount count)
{
    switch (count) {
        case tiny::wm::NotificationCount::Shown:
            return "always";
        case tiny::wm::NotificationCount::Hidden:
            return "never";
        case tiny::wm::NotificationCount::Auto:
            break;
    }
    return "";
}

//! The three kinds of default applications, with the field of each
using ValueMember = std::string SettingsForm::Values::*;

struct DefaultKindRow {
    SettingsForm::Field field;
    tiny::xdg::DefaultKind kind;
    ValueMember value;
};

constexpr DefaultKindRow default_kinds[] = {
        {SettingsForm::Field::FileManager, tiny::xdg::DefaultKind::FileManager,
         &SettingsForm::Values::file_manager},
        {SettingsForm::Field::WebBrowser, tiny::xdg::DefaultKind::WebBrowser,
         &SettingsForm::Values::web_browser},
        {SettingsForm::Field::ImageViewer, tiny::xdg::DefaultKind::ImageViewer,
         &SettingsForm::Values::image_viewer}};

//! The applications that are installed
std::vector<tiny::xdg::Application> installed_applications()
{
    const char* desktops = getenv("XDG_CURRENT_DESKTOP");
    const char* path = getenv("PATH");
    tiny::xdg::ApplicationIndex index;
    index.scan(tiny::xdg::application_dirs(getenv("XDG_DATA_HOME"),
                                           getenv("XDG_DATA_DIRS"),
                                           getenv("HOME")),
               tiny::xdg::message_locale(), desktops == nullptr ? "" : desktops,
               path == nullptr ? "" : path);
    return index.applications();
}

//! The files of the associations of the user and of the system
std::vector<std::string> association_files()
{
    const char* desktops = getenv("XDG_CURRENT_DESKTOP");
    return tiny::xdg::mimeapps_files(
            tiny::xdg::config_dir_list(getenv("XDG_CONFIG_HOME"),
                                       getenv("XDG_CONFIG_DIRS"),
                                       getenv("HOME")),
            tiny::xdg::data_dir_list(getenv("XDG_DATA_HOME"),
                                     getenv("XDG_DATA_DIRS"), getenv("HOME")),
            desktops == nullptr ? "" : desktops);
}

//! The form values with the default applications that the files name now
SettingsForm::Values
with_default_applications(SettingsForm::Values values,
                          const std::vector<tiny::xdg::Application>& apps)
{
    const std::vector<std::string> files = association_files();
    for (const auto& kind : default_kinds) {
        values.*kind.value = tiny::xdg::default_application(
                files, apps, tiny::xdg::default_kind_types(kind.kind).front());
    }
    return values;
}

//! The keyboard that the form starts from: the one of the settings or, when
//! they have none, the one that the X server has now
tiny::wm::KeyboardNames start_keyboard(::Display* display,
                                       const tiny::wm::Config& config)
{
    if (!config.keyboard_layout.empty()) {
        return {config.keyboard_layout, config.keyboard_variant,
                config.keyboard_options};
    }
    return tiny::wm::read_keyboard_names(display);
}

class SettingsApp : public tiny::XftWindow {
  public:
    SettingsApp(tiny::Display& display_arg, const tiny::wm::Config& config,
                std::string file_arg, std::string wallpaper_program_arg,
                std::vector<std::string> families):
        XftWindow(display_arg),
        file(std::move(file_arg)),
        wallpaper_program(std::move(wallpaper_program_arg)),
        scale(config.scale),
        metrics(SettingsForm::Metrics::scaled(config.scale)),
        monitors(tiny::wm::read_monitors(display_arg,
                                         XDefaultRootWindow(display_arg))),
        keyboard(start_keyboard(display_arg, config)),
        installed(installed_applications()),
        initial(with_default_applications(
                tiny::app::with_commands(
                        {config.font,
                         config.terminal_line,
                         tiny::number_text(config.scale),
                         tiny::number_text(config.font_size),
                         config.font_style,
                         config.xft_antialias,
                         config.xft_hinting,
                         config.xft_rgba,
                         tiny::wm::wallpaper_of(config, config.style,
                                                tiny::xdg::default_data_dirs()),
                         config.wallpaper_mode,
                         config.clock_format,
                         config.dock_mode == tiny::wm::DockMode::AutoHide
                                 ? ""
                                 : tiny::wm::dock_mode_name(config.dock_mode),
                         SettingsForm::monitor_value(monitors,
                                                     config.monitor_primary),
                         SettingsForm::monitor_value(monitors,
                                                     config.monitor_secondary),
                         config.monitor_placement == tiny::wm::Placement::Keep
                                 ? ""
                                 : tiny::wm::placement_name(
                                           config.monitor_placement),
                         config.lock_delay_minutes < 0
                                 ? ""
                                 : std::to_string(config.lock_delay_minutes),
                         display_off_value(config.display_off_minutes),
                         config.display_dpms ? "yes" : "no",
                         style_value(config),
                         tiny::wm::day_time_text(config.light_from),
                         tiny::wm::day_time_text(config.light_to),
                         look_value(config.panel_style),
                         look_value(config.dock_style),
                         config.dock_bar == tiny::wm::DockBar::Full
                                 ? ""
                                 : tiny::wm::dock_bar_name(config.dock_bar),
                         look_value(config.lock_style),
                         look_value(config.launcher_style),
                         config.session_autostart ? "yes" : "no",
                         config.session_confirm ? "yes" : "no",
                         tiny::wm::keyboard_switch_of(keyboard.options),
                         config.keyboard_indicator ? "yes" : "no",
                         config.cursor_theme,
                         config.cursor_size > 0
                                 ? std::to_string(config.cursor_size)
                                 : "",
                         config.system_tray ? "yes" : "no",
                         config.applications_menu ? "yes" : "no",
                         config.lock_before_sleep ? "yes" : "no",
                         config.xsettings ? "yes" : "no",
                         config.hot_corner,
                         clock_position_value(config.clock_position),
                         week_start_value(config.week_start),
                         notification_count_value(config.notification_count)},
                        config),
                installed)),
        form(initial, std::move(families), metrics, tiny::xdg::font_styles),
        ui_family(config.font),
        colors(tiny::app::app_colors(
                tiny::app::variant_in_use(display_arg, 0, config.style))),
        background(alloc_rgb(colors.background)),
        sidebar(alloc_rgb(colors.sidebar)),
        field(alloc_rgb(colors.field)),
        text_color(alloc_rgb(colors.text)),
        dim(alloc_rgb(colors.dim)),
        rule(alloc_rgb(colors.rule)),
        accent(alloc_rgb(colors.accent)),
        selected(alloc_rgb(colors.selected)),
        error(alloc_rgb(colors.error)),
        icons(display, DefaultRootWindow(display),
              tiny::xdg::default_data_dirs())
    {
        load_programs();
        load_keyboard();
        load_system_commands();
        load_plugins(config);
        // the font of the shell, when it can be opened, else any sans
        ui_font = text_font(ui_family);
        if (ui_font == nullptr) {
            ui_family = "sans";
            ui_font = text_font(ui_family);
        }

        form.set_plugins_supported(tiny::plugin::PluginHost::available());
        form.set_monitors(monitors);
        for (const auto& kind : default_kinds) {
            form.set_applications(kind.field, application_options(kind));
        }
        form.set_cursor_themes(tiny::wm::installed_cursor_themes(
                tiny::xdg::default_data_dirs(), getenv("HOME")));
        form.set_measure([this](const std::string& text) {
            return text_width(ui_font, text);
        });

        const int w = std::min(tiny::scaled(start_width, scale),
                               DisplayWidth(display, screen));
        // a screen that is lower than the form: the rest scrolls (with room
        // for the title bar and the panel)
        const int h = std::min(
                std::max(tiny::scaled(start_height, scale), form.form_height()),
                std::max(form.min_height(),
                         DisplayHeight(display, screen) * 80 / 100));
        form.resize(w, h);
        // (the least width is never more than the screen lets the window be)
        create({title, "tiny-settings", "TinySettings", w, h,
                std::min(w, tiny::scaled(start_width, scale) * 9 / 10),
                form.min_height(), 0, true});
    }

  protected:
    void on_resize(int w, int h) override { form.resize(w, h); }

    void on_button_release(const XButtonEvent& e) override
    {
        if (e.button == Button1 && form.release(e.x, e.y)) {
            act();
        }
    }

    void on_key(XKeyEvent& e) override
    {
        KeySym symbol = NoSymbol;
        const std::string typed = lookup(e, symbol);
        if ((e.state & ControlMask) != 0) {
            if (symbol == XK_q || symbol == XK_w) {
                quit();
            } else if (symbol == XK_v || symbol == XK_V) {
                paste(tiny::Clipboard::Which::Clipboard, e.time);
            } else if ((symbol == XK_c || symbol == XK_C) &&
                       form.view() == SettingsForm::View::Form &&
                       !SettingsForm::is_choice(form.focus()) &&
                       !form.text(form.focus()).empty()) {
                // there is no selection in a field: the whole text is copied;
                // nothing to copy leaves the clipboard as it is
                clipboard().own(tiny::Clipboard::Which::Clipboard,
                                form.text(form.focus()), e.time);
            } else if (symbol == XK_Page_Down || symbol == XK_Page_Up ||
                       symbol == XK_Tab || symbol == XK_ISO_Left_Tab) {
                const bool back = symbol == XK_Page_Up ||
                                  symbol == XK_ISO_Left_Tab ||
                                  (e.state & ShiftMask) != 0;
                if (form.key(back ? SettingsForm::Key::PrevSection
                                  : SettingsForm::Key::NextSection)) {
                    act();
                }
            }
            return;
        }
        if (symbol == XK_Insert && (e.state & ShiftMask) != 0) {
            paste(tiny::Clipboard::Which::Clipboard, e.time);
            return;
        }
        static const std::pair<KeySym, SettingsForm::Key> keys[] = {
                {XK_Up, SettingsForm::Key::Up},
                {XK_Down, SettingsForm::Key::Down},
                {XK_Left, SettingsForm::Key::Left},
                {XK_Right, SettingsForm::Key::Right},
                {XK_Delete, SettingsForm::Key::Delete},
                {XK_KP_Delete, SettingsForm::Key::Delete},
                {XK_Page_Up, SettingsForm::Key::PageUp},
                {XK_Page_Down, SettingsForm::Key::PageDown},
                {XK_Home, SettingsForm::Key::Home},
                {XK_End, SettingsForm::Key::End},
                {XK_Return, SettingsForm::Key::Return},
                {XK_KP_Enter, SettingsForm::Key::Return},
                {XK_BackSpace, SettingsForm::Key::Back},
                {XK_Escape, SettingsForm::Key::Escape},
                {XK_Tab, SettingsForm::Key::Tab},
                {XK_ISO_Left_Tab, SettingsForm::Key::BackTab}};
        for (const auto& [code, key] : keys) {
            if (symbol == code) {
                const bool back =
                        key == SettingsForm::Key::Tab && (e.state & ShiftMask);
                if (form.key(back ? SettingsForm::Key::BackTab : key)) {
                    act();
                }
                return;
            }
        }
        if (form.type(typed)) {
            act();
        }
    }

    void on_button_press(const XButtonEvent& e) override
    {
        if (e.button == Button1) {
            form.press(e.x, e.y);
        } else if (e.button == Button2) {
            paste(tiny::Clipboard::Which::Primary, e.time);
        } else if ((e.button == Button4 || e.button == Button5) &&
                   form.wheel(e.button == Button4 ? -1 : 1)) {
            act();
        }
    }

    //! Type the text of a selection into the focused field (one line of it)
    void paste(tiny::Clipboard::Which which, Time time)
    {
        clipboard().request(
                which,
                [this](const std::string& text) {
                    if (form.type(tiny::single_line(text))) {
                        update();
                    }
                },
                time);
    }

    //! The programs of the autostart: the list of the form and what writes it
    void load_programs()
    {
        const char* desktops = getenv("XDG_CURRENT_DESKTOP");
        const char* path = getenv("PATH");
        config_dirs = tiny::xdg::config_dir_list(getenv("XDG_CONFIG_HOME"),
                                                 getenv("XDG_CONFIG_DIRS"),
                                                 getenv("HOME"));
        autostart = tiny::xdg::autostart_items(
                config_dirs, desktops == nullptr ? "" : desktops,
                path == nullptr ? "" : path);
        std::vector<SettingsForm::Program> programs;
        for (const tiny::xdg::AutostartItem& item : autostart) {
            const bool skipped =
                    item.state == tiny::xdg::AutostartItem::State::Skipped;
            programs.push_back(
                    {item.app.id, item.name.empty() ? item.app.id : item.name,
                     item.system,
                     item.state == tiny::xdg::AutostartItem::State::On,
                     skipped ? item.reason : ""});
        }
        form.set_programs(std::move(programs));
    }

    //! The commands of the files of the system: the page of the commands shows
    //! them where the file of the user has nothing
    void load_system_commands()
    {
        std::vector<std::string> files = tiny::wm::config_files(
                getenv("XDG_CONFIG_HOME"), getenv("XDG_CONFIG_DIRS"),
                getenv("HOME"));
        files.erase(std::remove(files.begin(), files.end(), file), files.end());
        form.set_system_commands(
                tiny::app::with_commands({}, tiny::wm::load_config(files)));
    }

    //! The plugins that are installed: the list of the form, and what it
    //! started with, to write only what the user changed
    void load_plugins(const tiny::wm::Config& config)
    {
        const tiny::plugin::PluginDirs dirs = tiny::plugin::plugin_dirs(
                getenv("XDG_DATA_HOME"), getenv("XDG_DATA_DIRS"),
                getenv("HOME"));
        plugin_user_dir = dirs.user;
        plugin_order = config.panel_order;
        plugins_initial = tiny::app::plugin_rows(
                tiny::plugin::find_plugins(dirs), config);
        form.set_plugins(plugins_initial);
    }

    //! What the user did in the list of the plugins, for the file
    void plugin_values(std::vector<tiny::wm::IniValue>& changed)
    {
        for (auto& change : tiny::app::plugin_changes(
                     plugins_initial, form.plugins(), plugin_order)) {
            changed.push_back(std::move(change));
            plugins_changed = true;
        }
    }

    //! Delete the plugins of the user that were removed in the list, after the
    //! file is written; false (and `why`) when a directory can't be deleted
    bool remove_plugins(std::string& why)
    {
        for (const auto& row : form.plugins()) {
            if (row.remove && row.user) {
                if (!tiny::app::remove_plugin_directory(plugin_user_dir, row.id,
                                                        &why)) {
                    return false;
                }
                plugins_changed = true;
            }
        }
        return true;
    }

    //! The layouts of the keyboard: the list of the form, with the ones that
    //! are chosen now
    void load_keyboard()
    {
        const auto known =
                tiny::wm::read_keyboard_layouts(getenv("XKB_CONFIG_ROOT"));
        const auto chosen = tiny::wm::keyboard_chosen(keyboard.layout,
                                                      keyboard.variant, known);
        tiny::wm::keyboard_lists(chosen, initial_layout, initial_variant);
        form.set_layouts(known, chosen);
    }

    //! Turn on or off the programs that the user switched; false (and `why`)
    //! when a file can't be written
    bool save_programs(std::string& why)
    {
        const auto& programs = form.programs();
        for (size_t i = 0; i < programs.size() && i < autostart.size(); ++i) {
            const bool was =
                    autostart[i].state == tiny::xdg::AutostartItem::State::On;
            if (programs[i].enabled != was &&
                !tiny::xdg::set_autostart_enabled(config_dirs.front(),
                                                  autostart[i],
                                                  programs[i].enabled)) {
                why = "can't write " + programs[i].id + " in " +
                      config_dirs.front() + "/autostart.";
                return false;
            }
        }
        return true;
    }

    //! The programs that a default-application field offers: the ones that
    //! can be seen in a menu and open the kind, and the one that is the
    //! default now, even if it is not one of them (a hidden handler)
    std::vector<SettingsForm::AppOption>
    application_options(const DefaultKindRow& kind)
    {
        std::vector<SettingsForm::AppOption> options;
        for (const tiny::xdg::Application* app : tiny::xdg::applications_for(
                     installed,
                     tiny::xdg::default_kind_types(kind.kind).front())) {
            if (app->entry.visible()) {
                options.emplace_back(app->id, app->entry.name);
            }
        }
        const std::string& now = initial.*kind.value;
        const auto known = std::find_if(
                options.begin(), options.end(),
                [&](const auto& option) { return option.first == now; });
        const auto app =
                std::find_if(installed.begin(), installed.end(),
                             [&](const auto& a) { return a.id == now; });
        if (!now.empty() && known == options.end() && app != installed.end()) {
            options.emplace_back(
                    now, app->entry.name.empty() ? now : app->entry.name);
        }
        return options;
    }

    //! Make the applications that the user chose the default ones (what
    //! `mimeapps.list` is, not the file of the shell); the ones left as they
    //! were are not touched
    bool save_default_applications(const SettingsForm::Values& v,
                                   std::string& why)
    {
        for (const auto& kind : default_kinds) {
            const std::string& id = v.*kind.value;
            if (id == initial.*kind.value || id.empty()) {
                continue;
            }
            const auto app =
                    std::find_if(installed.begin(), installed.end(),
                                 [&](const auto& a) { return a.id == id; });
            if (app == installed.end()) {
                why = id + " is not installed.";
                return false;
            }
            if (!tiny::xdg::set_default_application(*app, kind.kind, "xdg-mime",
                                                    &why)) {
                return false;
            }
        }
        return true;
    }

    //! Paint after something changed, and act on what the user asked for
    void act()
    {
        switch (form.result()) {
            case SettingsForm::Result::Editing:
                break;
            case SettingsForm::Result::Cancelled:
                show_numbers(false);
                quit();
                return;
            case SettingsForm::Result::Saved:
                if (save()) {
                    tell_shell(2); // the shell reads [monitors] again
                    show_numbers(false);
                    quit();
                    return;
                }
                break;
        }
        update();
    }

    //! Write the file of the user; on a failure the form tells why
    bool save()
    {
        std::string why;
        if (file.empty()) {
            why = "Neither XDG_CONFIG_HOME nor HOME is set.";
        } else {
            // only what the user changed: the values that come from the global
            // file stay there, so a later change of that file is still seen
            const SettingsForm::Values v = form.clean_values();
            if (!config_dirs.empty() && !save_programs(why)) {
                form.reject("Not saved: " + why);
                return false;
            }
            if (!save_default_applications(v, why)) {
                form.reject("Not saved: " + why);
                return false;
            }
            std::vector<tiny::wm::IniValue> changed;
            plugin_values(changed);
            if (v.font != initial.font) {
                changed.push_back({"theme", "font", v.font});
            }
            if (v.scale != initial.scale) {
                changed.push_back({"display", "scale", v.scale});
            }
            if (v.size != initial.size) {
                changed.push_back({"theme", "font_size", v.size});
            }
            if (v.style != initial.style) {
                changed.push_back({"theme", "font_style", v.style});
            }
            for (const tiny::wm::XftOption option : xft_options) {
                if (xft_value(v, option) != xft_value(initial, option)) {
                    changed.push_back({"xft", tiny::wm::xft_key(option),
                                       xft_value(v, option)});
                }
            }
            if (v.terminal != initial.terminal) {
                changed.push_back({"commands", "terminal", v.terminal});
            }
            const bool wallpaper_changed =
                    v.wallpaper != initial.wallpaper ||
                    v.wallpaper_mode != initial.wallpaper_mode;
            if (v.wallpaper != initial.wallpaper) {
                changed.push_back({"wallpaper", "file", v.wallpaper});
            }
            if (v.wallpaper_mode != initial.wallpaper_mode) {
                changed.push_back({"wallpaper", "mode", v.wallpaper_mode});
            }
            if (v.clock_format != initial.clock_format) {
                changed.push_back({"panel", "clock_format", v.clock_format});
            }
            if (v.clock_position != initial.clock_position) {
                changed.push_back({"panel", "clock_position",
                                   v.clock_position.empty()
                                           ? "center"
                                           : v.clock_position});
            }
            if (v.week_start != initial.week_start) {
                changed.push_back(
                        {"panel", "week_start",
                         v.week_start.empty() ? "monday" : v.week_start});
            }
            if (v.notifications != initial.notifications) {
                changed.push_back(
                        {"panel", "notifications",
                         v.notifications.empty() ? "auto" : v.notifications});
            }
            if (v.dock != initial.dock) {
                // the first choice, "", is auto-hide
                changed.push_back(
                        {"dock", "mode", v.dock.empty() ? "autohide" : v.dock});
            }
            if (v.theme != initial.theme) {
                changed.push_back(
                        {"theme", "style", v.theme.empty() ? "dark" : v.theme});
            }
            if (v.light_from != initial.light_from) {
                changed.push_back({"theme", "light_from", v.light_from});
            }
            if (v.light_to != initial.light_to) {
                changed.push_back({"theme", "light_to", v.light_to});
            }
            if (v.panel_style != initial.panel_style) {
                changed.push_back(
                        {"panel", "style",
                         v.panel_style.empty() ? "auto" : v.panel_style});
            }
            if (v.dock_style != initial.dock_style) {
                changed.push_back(
                        {"dock", "style",
                         v.dock_style.empty() ? "auto" : v.dock_style});
            }
            if (v.dock_bar != initial.dock_bar) {
                changed.push_back({"dock", "bar",
                                   v.dock_bar.empty() ? "full" : v.dock_bar});
            }
            if (v.launcher_style != initial.launcher_style) {
                changed.push_back(
                        {"launcher", "style",
                         v.launcher_style.empty() ? "auto" : v.launcher_style});
            }
            if (v.lock_style != initial.lock_style) {
                changed.push_back(
                        {"lock", "style",
                         v.lock_style.empty() ? "auto" : v.lock_style});
            }
            if (v.lock_delay != initial.lock_delay) {
                // the first choice, "", is never
                changed.push_back(
                        {"lock", "delay",
                         v.lock_delay.empty() ? "never" : v.lock_delay});
            }
            if (v.display_off != initial.display_off) {
                // the first choice, "", leaves the X server as it is
                changed.push_back({"display", "off_after", v.display_off});
            }
            if (v.display_dpms != initial.display_dpms) {
                changed.push_back({"display", "dpms", v.display_dpms});
            }
            if (v.session_autostart != initial.session_autostart) {
                changed.push_back(
                        {"session", "autostart", v.session_autostart});
            }
            if (v.session_confirm != initial.session_confirm) {
                changed.push_back({"session", "confirm", v.session_confirm});
            }
            std::string layout;
            std::string variant;
            tiny::wm::keyboard_lists(form.layouts(), layout, variant);
            const bool layouts_changed =
                    layout != initial_layout || variant != initial_variant ||
                    v.keyboard_switch != initial.keyboard_switch;
            const bool indicator_changed =
                    v.keyboard_indicator != initial.keyboard_indicator;
            keyboard_changed = layouts_changed || indicator_changed;
            if (layouts_changed) {
                // the other options of the file stay, the switch is replaced
                changed.push_back({"keyboard", "layout", layout});
                changed.push_back({"keyboard", "variant", variant});
                changed.push_back(
                        {"keyboard", "options",
                         tiny::wm::keyboard_options_with_switch(
                                 keyboard.options, v.keyboard_switch)});
            }
            if (indicator_changed) {
                changed.push_back(
                        {"keyboard", "indicator", v.keyboard_indicator});
            }
            const bool cursor_changed =
                    v.cursor_theme != initial.cursor_theme ||
                    v.cursor_size != initial.cursor_size;
            if (v.cursor_theme != initial.cursor_theme) {
                changed.push_back({"theme", "cursor_theme", v.cursor_theme});
            }
            if (v.cursor_size != initial.cursor_size) {
                changed.push_back(
                        {"theme", "cursor_size",
                         v.cursor_size.empty() ? "0" : v.cursor_size});
            }
            if (v.primary_monitor != initial.primary_monitor) {
                changed.push_back({"monitors", "primary",
                                   v.primary_monitor.empty()
                                           ? "auto"
                                           : v.primary_monitor});
            }
            if (v.secondary_monitor != initial.secondary_monitor) {
                changed.push_back({"monitors", "secondary",
                                   v.secondary_monitor.empty()
                                           ? "auto"
                                           : v.secondary_monitor});
            }
            if (v.monitor_placement != initial.monitor_placement) {
                changed.push_back({"monitors", "placement",
                                   v.monitor_placement.empty()
                                           ? "keep"
                                           : v.monitor_placement});
            }
            if (v.system_tray != initial.system_tray) {
                changed.push_back({"panel", "system_tray", v.system_tray});
            }
            if (v.applications_menu != initial.applications_menu) {
                changed.push_back(
                        {"panel", "applications_menu", v.applications_menu});
            }
            if (v.lock_before_sleep != initial.lock_before_sleep) {
                changed.push_back(
                        {"lock", "before_sleep", v.lock_before_sleep});
            }
            if (v.xsettings != initial.xsettings) {
                changed.push_back({"theme", "xsettings", v.xsettings});
            }
            if (v.hot_corner != initial.hot_corner) {
                changed.push_back(
                        {"desktop", "hot_corner",
                         v.hot_corner.empty() ? "off" : v.hot_corner});
            }
            auto commands = tiny::app::command_changes(initial, v);
            // the shell can follow these while it runs
            const bool switches_changed =
                    !commands.empty() || v.system_tray != initial.system_tray ||
                    v.applications_menu != initial.applications_menu ||
                    v.lock_before_sleep != initial.lock_before_sleep ||
                    v.xsettings != initial.xsettings ||
                    v.hot_corner != initial.hot_corner ||
                    v.clock_format != initial.clock_format ||
                    v.clock_position != initial.clock_position ||
                    v.week_start != initial.week_start ||
                    v.notifications != initial.notifications;
            for (auto& change : commands) {
                changed.push_back(std::move(change));
            }
            if ((changed.empty() ||
                 tiny::wm::save_values(file, changed, &why)) &&
                remove_plugins(why)) {
                publish_xft(v);
                // a wallpaper that is removed goes at the next login: the
                // color of the theme belongs to tiny-shell
                if (wallpaper_changed && !v.wallpaper.empty() &&
                    tiny::spawn({wallpaper_program}) < 0) {
                    fprintf(stderr, "%s: can't run %s\n", "tiny-settings",
                            wallpaper_program.c_str());
                }
                if (keyboard_changed || plugins_changed || cursor_changed ||
                    switches_changed) {
                    // the shell sets the keyboard and the panel, and starts
                    // and stops the plugins, when it reads the file
                    const std::string problem = tiny::wm::request_reload(
                            display, XDefaultRootWindow(display));
                    if (!problem.empty()) {
                        fprintf(stderr, "tiny-settings: %s\n", problem.c_str());
                    }
                }
                return true;
            }
        }
        form.reject("Not saved: " + why);
        return false;
    }

    //! Put the changed rendering of text into the X resources, where the
    //! programs that start later find it; a failure is not worth stopping
    //! for, the file has the values and tiny-shell publishes them at login
    void publish_xft(const SettingsForm::Values& v)
    {
        std::vector<tiny::wm::ResourceChange> changes;
        for (const tiny::wm::XftOption option : xft_options) {
            if (xft_value(v, option) != xft_value(initial, option)) {
                for (auto& c :
                     tiny::wm::xft_resources(option, xft_value(v, option))) {
                    changes.push_back(std::move(c));
                }
            }
        }
        if (!changes.empty() &&
            !tiny::wm::publish_resources(display, changes)) {
            fprintf(stderr, "tiny-settings: can't change RESOURCE_MANAGER\n");
        }
    }

    XftFont* text_font(const std::string& family)
    {
        return font(family, metrics.text_size);
    }

    //! A frame of one pixel (two at a high scale) inside of the rectangle
    void frame(const XftColor& color, const tiny::Rect& r)
    {
        XftWindow::frame(color, r, std::max(1, metrics.row_height / 34));
    }

    //! A field with its text, and the cursor when it has the focus
    void paint_field(const tiny::Rect& r, const tiny::TextField& edited,
                     bool focused, bool wrong)
    {
        const int padding = metrics.padding;
        fill(field, r);
        const XftColor* border = focused ? &accent : &rule;
        if (wrong) {
            border = &error;
        }
        frame(*border, r);
        const int shift = form.shift(edited, r.width - 2 * padding);
        text_in(ui_font, text_color, r, padding, edited.text(), shift);
        if (focused && ui_font != nullptr) {
            const int before = text_width(
                    ui_font, edited.text().substr(0, edited.cursor()));
            const int line = std::max(1, metrics.row_height / 34);
            fill(text_color,
                 {r.x + padding + shift + before, r.y + metrics.row_height / 5,
                  line, metrics.row_height * 3 / 5});
        }
    }

    //! The number of every monitor is on its screen while the monitors are
    //! set (the shell shows them, over all the windows)
    void tell_shell(long what)
    {
        XEvent e = {};
        e.xclient.type = ClientMessage;
        e.xclient.window = XDefaultRootWindow(display);
        e.xclient.message_type = tiny::get_display()._TINY_SHELL_MONITORS;
        e.xclient.format = 32;
        e.xclient.data.l[0] = what;
        e.xclient.data.l[1] = static_cast<long>(get_window());
        XSendEvent(display, XDefaultRootWindow(display), False,
                   SubstructureRedirectMask | SubstructureNotifyMask, &e);
        XFlush(display);
    }

    void show_numbers(bool on)
    {
        if (on != numbers_shown) {
            numbers_shown = on;
            tell_shell(on ? 1 : 0);
        }
    }

    void paint() override
    {
        show_numbers(form.view() == SettingsForm::View::Form &&
                     form.section() == SettingsForm::Section::Displays);
        fill(background, {0, 0, width, height});
        switch (form.view()) {
            case SettingsForm::View::Picker:
                paint_picker();
                break;
            case SettingsForm::View::Programs:
                paint_programs();
                break;
            case SettingsForm::View::Plugins:
                paint_plugins();
                break;
            case SettingsForm::View::PluginSettings:
            case SettingsForm::View::Commands:
                paint_page();
                break;
            case SettingsForm::View::Layouts:
                paint_layouts();
                break;
            case SettingsForm::View::Shortcuts:
                paint_shortcuts();
                break;
            case SettingsForm::View::Form:
                paint_form();
                break;
        }
    }

    void paint_button(const tiny::Rect& r, const std::string& label,
                      bool enabled, bool focused = false)
    {
        fill(focused ? selected : field, r);
        frame(enabled ? accent : rule, r);
        if (focused) { // the frame is twice as thick
            const int line = std::max(1, metrics.row_height / 34);
            frame(accent, {r.x + line, r.y + line, r.width - 2 * line,
                           r.height - 2 * line});
        }
        text_in(ui_font, enabled ? text_color : dim, r,
                std::max(0, (r.width - text_width(ui_font, label)) / 2), label);
    }

    //! The row of the message: what is wrong, else the hint
    void paint_message(const std::string& wrong, const char* note)
    {
        const tiny::Rect message = form.message_rect();
        if (!wrong.empty()) {
            text_in(ui_font, error, message, 0,
                    fit(ui_font, wrong, message.width));
        } else {
            text_in(ui_font, dim, message, 0,
                    fit(ui_font, note, message.width));
        }
    }

    //! A choice: the name of its value, an arrow at each end (a click on the
    //! left half goes back, on the right half goes on)
    void paint_choice(const tiny::Rect& r, const std::string& label,
                      bool focused)
    {
        fill(field, r);
        frame(focused ? accent : rule, r);
        const std::string back = "\xE2\x80\xB9";
        const std::string next = "\xE2\x80\xBA";
        const int padding = metrics.padding;
        text_in(ui_font, dim, r, padding, back);
        text_in(ui_font, text_color, r,
                padding + text_width(ui_font, back) + padding, label);
        text_in(ui_font, dim, r,
                std::max(0, r.width - padding - text_width(ui_font, next)),
                next);
    }

    //! A field that opens a page: what the page holds, as plain text so that
    //! it does not look like a value, and the button that opens it
    void paint_page_field(SettingsForm::Field id)
    {
        const tiny::Rect r = form.field_rect(id);
        text_in(ui_font, dim, r, metrics.padding,
                fit(ui_font, form.summary(id),
                    std::max(1, r.width - metrics.padding)));
        paint_button(form.button_rect(id), SettingsForm::button_label(id), true,
                     form.focus() == id);
    }

    //! The box of a row of a list: filled when the row is chosen
    void paint_check(const tiny::Rect& row, bool on, bool fixed)
    {
        const int box = metrics.row_height / 2;
        const tiny::Rect check = {row.x + metrics.margin,
                                  row.y + (row.height - box) / 2, box, box};
        frame(fixed ? rule : accent, check);
        if (on) {
            fill(accent,
                 {check.x + 3, check.y + 3, std::max(1, check.width - 6),
                  std::max(1, check.height - 6)});
        }
    }

    //! The list of the layouts of the keyboard: a box that is filled for a
    //! chosen one, its name, and on the right the place in the order of
    //! switching and the name of the layout for XKB
    void paint_layouts()
    {
        const std::string find = form.layouts_find();
        text_in(ui_font, text_color, form.search_rect(), 0,
                find.empty() ? "Layouts of the keyboard" : "Find: " + find);
        const auto& rows = form.layout_rows();
        if (rows.empty()) {
            text_in(ui_font, dim, form.row_rect(0), metrics.margin,
                    "The system has no list of layouts");
        }
        const size_t end =
                std::min(rows.size(), form.first() + form.visible_rows());
        const int box = metrics.row_height / 2;
        for (size_t i = form.first(); i < end; ++i) {
            const tiny::Rect row = form.row_rect(i);
            const SettingsForm::Layout& item = rows[i];
            if (i == form.selected()) {
                fill(selected, row);
            }
            paint_check(row, item.order != 0, false);
            const std::string id = item.layout.id +
                                   (item.layout.variant.empty()
                                            ? ""
                                            : "(" + item.layout.variant + ")");
            const std::string where =
                    item.order == 0 ? id
                                    : std::to_string(item.order) + "  " + id;
            const int where_width = text_width(ui_font, where);
            const int name_x = metrics.margin + box + metrics.padding;
            text_in(ui_font, text_color, row, name_x,
                    fit(ui_font, item.layout.name,
                        std::max(1, width - name_x - where_width -
                                            2 * metrics.margin)));
            text_in(ui_font, item.order == 0 ? dim : accent, row,
                    width - metrics.margin - where_width, where);
        }
        paint_message("", "Type to find; Space chooses; four at most.");
        paint_button(form.cancel_rect(), "Cancel", true);
        paint_button(form.save_rect(), "Done", true);
    }

    //! The list of the shortcuts of the shell: the keys and what they do
    void paint_shortcuts()
    {
        text_in(ui_font, text_color, form.search_rect(), 0,
                "Keys of the shell");
        const auto& rows = form.shortcut_rows();
        int keys_width = 0;
        for (const auto& shortcut : rows) {
            keys_width =
                    std::max(keys_width, text_width(ui_font, shortcut.keys));
        }
        const int action_x = metrics.margin + keys_width + 2 * metrics.padding;
        const size_t end =
                std::min(rows.size(), form.first() + form.visible_rows());
        for (size_t i = form.first(); i < end; ++i) {
            const tiny::Rect row = form.row_rect(i);
            if (i == form.selected()) {
                fill(selected, row);
            }
            text_in(ui_font, accent, row, metrics.margin, rows[i].keys);
            text_in(ui_font, text_color, row, action_x,
                    fit(ui_font, rows[i].action,
                        std::max(1, width - action_x - metrics.margin)));
        }
        paint_message("", "The shortcuts follow the layout of the keyboard.");
        paint_button(form.save_rect(), "Close", true);
    }

    //! The list of the programs of the autostart: a box that is filled when
    //! the program starts, its name, and on the right where it comes from
    void paint_programs()
    {
        text_in(ui_font, text_color, form.search_rect(), 0,
                "Programs that start with the session");
        const auto& programs = form.programs();
        if (programs.empty()) {
            text_in(ui_font, dim, form.row_rect(0), metrics.margin,
                    "No program in the autostart directories");
        }
        const size_t end =
                std::min(programs.size(), form.first() + form.visible_rows());
        const int box = metrics.row_height / 2;
        for (size_t i = form.first(); i < end; ++i) {
            const tiny::Rect row = form.row_rect(i);
            const SettingsForm::Program& program = programs[i];
            if (i == form.selected()) {
                fill(selected, row);
            }
            const bool fixed = !program.reason.empty();
            paint_check(row, program.enabled, fixed);
            const std::string origin = program.system ? "System" : "User";
            const std::string where =
                    fixed ? origin + ", " + program.reason : origin;
            const int where_width = text_width(ui_font, where);
            const int name_x = metrics.margin + box + metrics.padding;
            text_in(ui_font, fixed ? dim : text_color, row, name_x,
                    fit(ui_font, program.name,
                        std::max(1, width - name_x - where_width -
                                            2 * metrics.margin)));
            text_in(ui_font, dim, row, width - metrics.margin - where_width,
                    where);
        }
        paint_message("", "Space or a click switches a program on or off.");
        paint_button(form.cancel_rect(), "Cancel", true);
        paint_button(form.save_rect(), "Done", true);
    }

    //! The list of the plugins: a box that is filled when the plugin runs, its
    //! name and version, and on the right where it comes from. It is the
    //! section Plugins, or a page of its own when plugins can't run
    void paint_plugins()
    {
        const bool section = form.shows_sidebar();
        if (section) {
            paint_sidebar();
        } else {
            text_in(ui_font, text_color, form.search_rect(), 0, "Plugins");
        }
        const auto& plugins = form.plugins();
        if (plugins.empty()) {
            const tiny::Rect row = form.row_rect(0);
            text_in(ui_font, dim, row, metrics.margin,
                    fit(ui_font, "No plugin is installed",
                        std::max(1, row.width - 2 * metrics.margin)));
        }
        const size_t end =
                std::min(plugins.size(), form.first() + form.visible_rows());
        const int box = metrics.row_height / 2;
        for (size_t i = form.first(); i < end; ++i) {
            const tiny::Rect row = form.row_rect(i);
            const SettingsForm::PluginRow& plugin = plugins[i];
            if (i == form.selected()) {
                fill(selected, row);
            }
            const bool fixed = !plugin.reason.empty() || plugin.remove;
            paint_check(row, plugin.enabled && !plugin.remove, fixed);
            std::string where = plugin.origin;
            if (plugin.remove) {
                where = "Removed when saved";
            } else if (!plugin.reason.empty()) {
                where = "Broken";
            }
            // the buttons have a column of their own, so the origins line up
            const tiny::Rect button = form.plugin_button_rect(i);
            const int where_end = button.x - row.x - metrics.padding;
            const int name_x = metrics.margin + box + metrics.padding;
            std::string name = plugin.name;
            if (!plugin.version.empty()) {
                name += " " + plugin.version;
            }
            // a narrow row: a long origin must not push the name out
            const int room = where_end - name_x - metrics.padding;
            where = fit(ui_font, where,
                        std::max(1, SettingsForm::plugin_origin_width(
                                            room, text_width(ui_font, name),
                                            text_width(ui_font, where))));
            const int where_width = text_width(ui_font, where);
            text_in(ui_font, fixed ? dim : text_color, row, name_x,
                    fit(ui_font, name, std::max(1, room - where_width)));
            text_in(ui_font, plugin.remove ? error : dim, row,
                    where_end - where_width, where);
            if (!plugin.specs.empty()) {
                paint_button(button, "Settings…", true);
            }
        }
        std::string note =
                "Space switches, Right opens the settings, Delete removes "
                "yours.";
        if (form.selected() < plugins.size() &&
            !plugins[form.selected()].description.empty()) {
            note = plugins[form.selected()].description;
        }
        paint_wrapped_message(form.plugins_problem(), note);
        paint_button(form.cancel_rect(), "Cancel", true);
        paint_button(form.save_rect(), section ? "Save" : "Done",
                     !section || form.problem().empty());
    }

    //! The message in two lines of small letters, for the longer texts
    void paint_wrapped_message(const std::string& wrong,
                               const std::string& note)
    {
        const tiny::Rect r = form.message_rect();
        paint_small(wrong.empty() ? dim : error, r,
                    wrong.empty() ? note : wrong, 2);
    }

    //! A text wrapped into at most `most` lines of small letters that fill the
    //! rectangle; the rest of a longer one is cut with "…", not dropped
    void paint_small(const XftColor& color, const tiny::Rect& r,
                     const std::string& text, size_t most)
    {
        XftFont* small = font(ui_family, metrics.text_size * 4 / 5);
        if (small == nullptr) {
            small = ui_font;
        }
        auto lines = wrap(small, text, r.width);
        if (lines.size() > most) {
            std::string rest;
            for (size_t i = most - 1; i < lines.size(); ++i) {
                rest += (rest.empty() ? "" : " ") + lines[i];
            }
            lines.resize(most);
            lines[most - 1] = fit(small, rest, r.width);
        }
        const int line_height = r.height / static_cast<int>(most);
        for (size_t i = 0; i < lines.size(); ++i) {
            text_in(small, color,
                    {r.x, r.y + static_cast<int>(i) * line_height, r.width,
                     line_height},
                    0, lines[i]);
        }
    }

    //! The name of the value of a setting of a plugin, as it is shown
    static std::string page_value_label(const tiny::plugin::SettingSpec& spec,
                                        const std::string& value)
    {
        if (spec.type == tiny::plugin::SettingType::Toggle) {
            return value == "yes" ? "Yes" : "No";
        }
        for (const auto& choice : spec.choices) {
            if (choice.value == value) {
                return choice.label;
            }
        }
        return value;
    }

    //! A page of settings (of a plugin, or the commands of the main menu): the
    //! name on the left, the value on the right (a choice goes through its
    //! values, a text is typed)
    void paint_page()
    {
        const auto& page = form.page();
        text_in(ui_font, text_color, form.search_rect(), 0,
                form.view() == SettingsForm::View::Commands
                        ? page.name
                        : page.name + " settings");
        const int value_x = std::max(width / 2, metrics.margin + 150);
        const size_t end =
                std::min(page.specs.size(), form.first() + form.visible_rows());
        for (size_t i = form.first(); i < end; ++i) {
            const tiny::Rect row = form.row_rect(i);
            const auto& spec = page.specs[i];
            const bool current = i == form.selected();
            if (current) {
                fill(selected, row);
            }
            text_in(ui_font, text_color, row, metrics.margin,
                    fit(ui_font, spec.label,
                        std::max(1,
                                 value_x - metrics.margin - metrics.padding)));
            const tiny::Rect box = {
                    value_x, row.y + 2,
                    std::max(1, width - value_x - metrics.margin),
                    row.height - 4};
            const bool typed = spec.type == tiny::plugin::SettingType::Text ||
                               spec.type == tiny::plugin::SettingType::Number;
            if (!typed) {
                paint_choice(box, page_value_label(spec, page.values[i]),
                             current);
                continue;
            }
            const bool wrong = !form.page_value_valid(i);
            if (current) {
                paint_field(box, form.page_edit(), true, wrong);
            } else {
                paint_field(box, tiny::TextField(page.values[i]), false, wrong);
            }
            text_in(ui_font, dim, box, metrics.padding, form.placeholder(i));
        }
        const std::string wrong =
                form.status().empty() ? form.page_problem() : form.status();
        const char* note = "Space, a click or the arrows change a value.";
        if (form.selected() < page.specs.size() &&
            !page.specs[form.selected()].note.empty()) {
            note = page.specs[form.selected()].note.c_str();
        }
        paint_message(wrong, note);
        paint_button(form.cancel_rect(), "Cancel", true);
        paint_button(form.save_rect(), "Done", wrong.empty());
    }

    //! The panel with the sections, the one that shows is marked
    void paint_sidebar()
    {
        fill(sidebar, form.sidebar_rect());
        fill(rule, {form.sidebar_rect().width - 1, 0, 1, height});
        for (size_t i = 0; i < SettingsForm::section_count; ++i) {
            const auto section = static_cast<SettingsForm::Section>(i);
            const tiny::Rect r = form.section_rect(section);
            if (section == form.section()) {
                fill(selected, r);
                fill(accent,
                     {r.x, r.y, std::max(1, metrics.row_height / 8), r.height});
            }
            const int size = std::max(12, metrics.row_height / 2);
            const int icon_x = r.x + metrics.margin;
            put_icon(SettingsForm::section_icon(section), size,
                     {icon_x, r.y, size, r.height}, colors.text,
                     section == form.section() ? colors.selected
                                               : colors.sidebar);
            text_in(ui_font, text_color, r,
                    metrics.margin + size + metrics.padding,
                    SettingsForm::section_title(section));
        }
    }

    //! A symbolic icon in the color of the text over a known background (the
    //! picture is drawn opaque); nothing when the icon is not installed
    void put_icon(const std::string& name, int size, const tiny::Rect& r,
                  uint32_t ink, uint32_t background_rgb)
    {
        const auto key = std::make_tuple(name, size, ink, background_rgb);
        auto found = icon_cache.find(key);
        if (found == icon_cache.end()) {
            std::optional<tiny::image::Image> made;
            if (const auto drawn = icons.render(name, size, ink)) {
                made = tiny::image::over(*drawn, background_rgb);
            }
            found = icon_cache.emplace(key, std::move(made)).first;
        }
        if (found->second) {
            put_picture(*found->second, r);
        }
    }

    //! The small picture of the wallpaper, so the user sees that the path is
    //! right; it is read when the field is left (not at every key: a photo
    //! takes a moment to decode)
    void refresh_thumbnail()
    {
        const std::string path(
                tiny::trim(form.text(SettingsForm::Field::Wallpaper)));
        const tiny::Rect r = form.thumbnail_rect();
        if (path == thumb_path && r.width == thumb_box.width &&
            r.height == thumb_box.height) {
            return;
        }
        thumb_path = path;
        thumb_box = r;
        thumb.reset();
        if (!path.empty()) {
            thumb = tiny::app::wallpaper_thumbnail(path, getenv("HOME"),
                                                   r.width, r.height);
        }
    }

    void paint_thumbnail()
    {
        if (form.focus() != SettingsForm::Field::Wallpaper) {
            refresh_thumbnail();
        }
        const tiny::Rect r = form.thumbnail_rect();
        fill(field, r);
        frame(rule, r);
        const bool current =
                thumb_path ==
                tiny::trim(form.text(SettingsForm::Field::Wallpaper));
        if (thumb && current) {
            put_picture(*thumb, r);
        } else {
            std::string why = "Leave the field to see the picture";
            if (form.text(SettingsForm::Field::Wallpaper).empty()) {
                why = "No wallpaper";
            } else if (current) {
                why = "Not a PNG or JPEG that can be read";
            }
            text_in(ui_font, dim, r, metrics.padding, why);
        }
    }

    //! Draw an opaque picture in the middle of a rectangle
    void put_picture(const tiny::image::Image& picture, const tiny::Rect& r)
    {
        Visual* visual = DefaultVisual(display, screen);
        if (visual->c_class != TrueColor ||
            DefaultDepth(display, screen) < 24) {
            return;
        }
        XImage* image = XCreateImage(
                display, visual,
                static_cast<unsigned>(DefaultDepth(display, screen)), ZPixmap,
                0, nullptr, static_cast<unsigned>(picture.width),
                static_cast<unsigned>(picture.height), 32, 0);
        if (image == nullptr) {
            return;
        }
        std::vector<uint32_t> pixels = picture.pixels; // 0xAARRGGBB
        image->data = reinterpret_cast<char*>(pixels.data());
        XPutImage(display, buffer, DefaultGC(display, screen), image, 0, 0,
                  r.x + (r.width - picture.width) / 2,
                  r.y + (r.height - picture.height) / 2,
                  static_cast<unsigned>(picture.width),
                  static_cast<unsigned>(picture.height));
        image->data = nullptr; // the vector owns it
        XDestroyImage(image);
    }

    void paint_form()
    {
        paint_sidebar();
        if (form.section() == SettingsForm::Section::Appearance) {
            paint_thumbnail();
        }
        static const struct {
            SettingsForm::Field id;
            const char* label;
        } rows[] = {{SettingsForm::Field::Font, "Font"},
                    {SettingsForm::Field::Size, "Size"},
                    {SettingsForm::Field::Style, "Style"},
                    {SettingsForm::Field::Terminal, "Terminal"},
                    {SettingsForm::Field::FileManager, "Folders"},
                    {SettingsForm::Field::WebBrowser, "Web"},
                    {SettingsForm::Field::ImageViewer, "Pictures"},
                    {SettingsForm::Field::Scale, "Scale"},
                    {SettingsForm::Field::Antialias, "Antialias"},
                    {SettingsForm::Field::Hinting, "Hinting"},
                    {SettingsForm::Field::Rgba, "Subpixel"},
                    {SettingsForm::Field::Wallpaper, "Wallpaper"},
                    {SettingsForm::Field::WallpaperMode, "Placement"},
                    {SettingsForm::Field::ClockFormat, "Clock"},
                    {SettingsForm::Field::Dock, "Dock"},
                    {SettingsForm::Field::PrimaryMonitor, "Primary"},
                    {SettingsForm::Field::SecondaryMonitor, "Secondary"},
                    {SettingsForm::Field::MonitorPlacement, "Position"},
                    {SettingsForm::Field::LockDelay, "Lock after"},
                    {SettingsForm::Field::DisplayOff, "Display off"},
                    {SettingsForm::Field::DisplayDpms, "DPMS"},
                    {SettingsForm::Field::Theme, "Style"},
                    {SettingsForm::Field::LightFrom, "Light from"},
                    {SettingsForm::Field::LightTo, "Dark from"},
                    {SettingsForm::Field::PanelStyle, "Panel"},
                    {SettingsForm::Field::DockStyle, "Dock"},
                    {SettingsForm::Field::DockBar, "Dock bar"},
                    {SettingsForm::Field::LauncherStyle, "Launcher"},
                    {SettingsForm::Field::LockStyle, "Lock style"},
                    {SettingsForm::Field::SessionAutostart, "Autostart"},
                    {SettingsForm::Field::SessionPrograms, "Programs"},
                    {SettingsForm::Field::SessionConfirm, "Confirm"},
                    {SettingsForm::Field::KeyboardLayouts, "Layouts"},
                    {SettingsForm::Field::KeyboardSwitch, "Switch"},
                    {SettingsForm::Field::KeyboardIndicator, "In panel"},
                    {SettingsForm::Field::KeyboardShortcuts, "Shortcuts"},
                    {SettingsForm::Field::Plugins, "Plugins"},
                    {SettingsForm::Field::CursorTheme, "Pointer"},
                    {SettingsForm::Field::CursorSize, "Pointer size"},
                    {SettingsForm::Field::SystemTray, "Tray icons"},
                    {SettingsForm::Field::ApplicationsMenu, "Applications"},
                    {SettingsForm::Field::LockBeforeSleep, "Sleep lock"},
                    {SettingsForm::Field::Xsettings, "App theme"},
                    {SettingsForm::Field::HotCorner, "Top left corner"},
                    {SettingsForm::Field::ClockPosition, "Clock at"},
                    {SettingsForm::Field::WeekStart, "Week starts"},
                    {SettingsForm::Field::Notifications, "Notifications"},
                    {SettingsForm::Field::Commands, "Commands"}};
        for (const auto& row : rows) {
            if (SettingsForm::section_of(row.id) != form.section()) {
                continue;
            }
            text_in(ui_font, text_color, form.label_rect(row.id), 0, row.label);
            if (SettingsForm::opens_list(row.id)) {
                paint_page_field(row.id);
                continue;
            }
            const tiny::Rect r = form.field_rect(row.id);
            if (SettingsForm::is_choice(row.id)) {
                paint_choice(r, form.choice_label(row.id),
                             form.focus() == row.id);
                continue;
            }
            paint_field(r, form.field(row.id), form.focus() == row.id,
                        !form.problem(row.id).empty());
        }
        paint_notes();
        if (form.section() == SettingsForm::Section::Fonts) {
            paint_button(form.choose_rect(),
                         SettingsForm::button_label(SettingsForm::Field::Font),
                         true);
        }
        // what scrolled under the message and the buttons is covered
        fill(background, form.footer_rect());
        const tiny::Rect scroll_bar = form.form_thumb();
        if (scroll_bar.height > 0) {
            fill(dim, scroll_bar);
        }

        std::string wrong = form.problem();
        if (wrong.empty()) {
            wrong = form.status();
        }
        const char* note = SettingsForm::hint(form.focus());
        paint_message(wrong, *note != '\0' ? note : hint);

        paint_button(form.cancel_rect(), "Cancel", true);
        paint_button(form.save_rect(), "Save", form.problem().empty());
    }

    //! What a field does, in small letters under it (see `note()`)
    void paint_notes()
    {
        for (const SettingsForm::Field f :
             SettingsForm::section_fields(form.section())) {
            const char* note = SettingsForm::note(f);
            if (*note != '\0') {
                paint_small(dim, form.note_rect(f), note, 3);
            }
        }
    }

    void paint_preview()
    {
        const tiny::Rect r = form.preview_rect();
        fill(field, r);
        frame(rule, r);
        if (!form.pick_problem().empty()) {
            text_in(ui_font, error, r, metrics.padding, form.pick_problem());
            return;
        }
        if (form.preview_family().empty()) {
            return;
        }
        // the size is the one of the shell, so it follows the scale
        XftFont* f = font_by_name(tiny::xft_name(
                form.preview_family(), form.preview_size() * scale,
                tiny::xft_style(form.pick_style())));
        text_in(f != nullptr ? f : ui_font, text_color, r, metrics.padding,
                SettingsForm::preview_text());
    }

    void paint_picker()
    {
        // the fonts of the rows that show are never thrown away mid-paint
        if (cached_fonts() > font_cache_limit + 2 * form.visible_rows()) {
            close_fonts();
            ui_font = text_font(ui_family);
        }
        const int padding = metrics.padding;
        const tiny::Rect search = form.search_rect();
        const bool in_search = form.pane() == SettingsForm::Pane::Search;
        if (form.query().empty() && !in_search) {
            fill(field, search);
            frame(rule, search);
            text_in(ui_font, dim, search, padding, "Type to search the fonts");
        } else {
            paint_field(search, form.search_field(), in_search, false);
        }

        if (form.families().empty()) {
            const tiny::Rect none = form.row_rect(0);
            text_in(ui_font, dim, none, padding, "No font matches");
        }
        const size_t end = std::min(form.families().size(),
                                    form.first() + form.visible_rows());
        for (size_t i = form.first(); i < end; ++i) {
            const tiny::Rect row = form.row_rect(i);
            const std::string& family = form.families()[i];
            if (i == form.selected()) {
                fill(selected, row);
            }
            // every family in its own font; the name in the font of the form
            // when the family has no glyphs for it
            XftFont* f = text_font(family);
            text_in(f != nullptr ? f : ui_font, text_color, row, metrics.margin,
                    family);
        }

        paint_preview();

        text_in(ui_font, text_color, form.size_label_rect(), 0, "Size");
        paint_field(form.size_rect(), form.size_field(),
                    form.pane() == SettingsForm::Pane::Size,
                    !form.pick_problem().empty());
        text_in(ui_font, text_color, form.style_label_rect(), 0, "Style");
        const tiny::Rect style = form.style_rect();
        fill(field, style);
        frame(form.pane() == SettingsForm::Pane::Style ? accent : rule, style);
        const std::string label =
                form.pick_style().empty() ? "Default" : form.pick_style();
        text_in(ui_font, text_color, style, padding,
                "\xE2\x80\xB9  " + label + "  \xE2\x80\xBA");

        paint_button(form.cancel_rect(), "Cancel", true);
        paint_button(form.save_rect(), "Select", form.pick_problem().empty());
    }

    std::string thumb_path;              //!< what `thumb` is the picture of
    tiny::Rect thumb_box = {0, 0, 0, 0}; //!< and the box it was made for
    std::optional<tiny::image::Image> thumb;
    std::string file; //!< of the user, empty when its place is not known
    std::string wallpaper_program; //!< draws the wallpaper after it is saved
    std::vector<std::string> config_dirs; //!< the first one is the user's
    std::vector<tiny::xdg::AutostartItem> autostart; //!< as the files say now
    double scale;
    SettingsForm::Metrics metrics;
    tiny::wm::Monitors monitors; //!< the monitors the form offers
    bool numbers_shown = false;
    //! The keyboard that the form started with: the files or else the server
    tiny::wm::KeyboardNames keyboard;
    std::vector<tiny::xdg::Application> installed; //!< the installed ones
    SettingsForm::Values initial;                  //!< what the files say now
    //! The layouts and the variants of `keyboard` as the form makes them, to
    //! see whether the user changed them
    std::string initial_layout;
    std::string initial_variant;
    bool keyboard_changed = false; //!< the keyboard settings were changed
    bool plugins_changed = false;  //!< the plugins were switched or set
    std::string plugin_user_dir;   //!< where the plugins of the user are
    //! The plugins as the files say now
    std::vector<SettingsForm::PluginRow> plugins_initial;
    std::vector<std::string> plugin_order; //!< `[panel] order`
    SettingsForm form;
    std::string ui_family; //!< the family of `ui_font`
    XftFont* ui_font = nullptr;
    tiny::app::AppColors colors;
    XftColor& background;
    XftColor& sidebar;
    XftColor& field;
    XftColor& text_color;
    XftColor& dim;
    XftColor& rule;
    XftColor& accent;
    XftColor& selected;
    XftColor& error;
    tiny::wm::SymbolicIcons icons;
    //! The icons made for a name, a size, a color and a background
    std::map<std::tuple<std::string, int, uint32_t, uint32_t>,
             std::optional<tiny::image::Image>>
            icon_cache;
};

} // namespace

int main(int argc, char** argv)
{
    if (argc > 1) {
        const bool help = std::strcmp(argv[1], "--help") == 0;
        fprintf(help ? stdout : stderr,
                "usage: %s\nChanges the font (its size and style), the "
                "terminal, the scale of tiny-shell, the rendering of text "
                "(antialiasing, hinting, subpixel order) and the wallpaper "
                "(the path of a PNG or JPEG and how it covers the screen).\n"
                "The settings are written to the configuration file of the "
                "user and are used\nafter the next login; the rendering of "
                "text is also used by the programs that start later and the "
                "wallpaper is drawn at once.\n",
                argv[0]);
        return help ? EXIT_SUCCESS : 2;
    }
    // the characters only: the numbers of the file always have a decimal point
    setlocale(LC_CTYPE, "");
    setlocale(LC_COLLATE, ""); // the order of the names of the programs

    // the values in use now: the files of the system and of the user together
    std::vector<std::string> problems;
    const tiny::wm::Config config = tiny::wm::load_config(
            tiny::wm::config_files(getenv("XDG_CONFIG_HOME"),
                                   getenv("XDG_CONFIG_DIRS"), getenv("HOME")),
            &problems);
    for (const std::string& problem : problems) {
        fprintf(stderr, "%s: %s\n", argv[0], problem.c_str());
    }

    try {
        tiny::Display::init();
        SettingsApp app(tiny::get_display(), config,
                        tiny::wm::user_config_file(getenv("XDG_CONFIG_HOME"),
                                                   getenv("HOME")),
                        tiny::sibling_program(argv[0], "tiny-wallpaper"),
                        tiny::xdg::font_families());
        app.run();
    } catch (const std::exception& e) {
        fprintf(stderr, "%s: %s\n", argv[0], e.what());
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
