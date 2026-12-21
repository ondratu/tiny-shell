#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "style.h"
#include "wm/calendar_month.h"
#include "wm/dock_mode.h"
#include "wm/monitors.h"
#include "wm/panel_layout.h"
#include "wm/power.h"

namespace tiny::wm {

/**
 * @short The settings of tiny-shell, from the configuration files.
 *
 * The members have the defaults that are used when no file sets them.
 *
 * ```
 * [theme]
 * scale = 1.5
 * font = DejaVu Sans,sans
 * font_size = 12
 * font_style = Bold
 * style = auto
 * light_from = 07:00
 * light_to = 19:00
 * xsettings = yes
 * gtk_theme = Adwaita
 * gtk_theme_dark = Adwaita-dark
 * cursor_theme = Adwaita
 * cursor_size = 32
 *
 * [xft]
 * antialias = yes
 * hinting = slight
 * rgba = rgb
 *
 * [wallpaper]
 * file = ~/Pictures/mountains.jpg
 * mode = fill
 *
 * [commands]
 * reboot = sudo reboot
 * poweroff = doas poweroff
 * terminal = xterm -e
 * lock = tiny-lock
 *
 * [lock]
 * auth = auto
 * pam_service = tiny-lock
 * delay = 5
 * before_sleep = yes
 *
 * [display]
 * off_after = 15
 *
 * [session]
 * autostart = yes
 * confirm = no
 *
 * [keyboard]
 * layout = cz,us
 * variant = ,qwerty
 * options = grp:caps_toggle
 * indicator = yes
 *
 * [panel]
 * clock_format = %A %e %B %R
 * clock_position = center
 * week_start = monday
 * notifications = auto
 * order = volume;battery;weather
 * applications_menu = yes
 * system_tray = yes
 *
 * [monitors]
 * primary = auto
 * secondary = 2
 * placement = right
 *
 * [dock]
 * mode = autohide
 * click_active = minimize
 * show_desktop = no
 * favorites = firefox.desktop;org.gnome.Nautilus.desktop
 *
 * [plugin.weather]
 * enabled = yes
 * location = Prague
 * ```
 */
//! The settings of one plugin: the section `[plugin.<id>]`
struct PluginConfig {
    //! `enabled`: switched on or off by the user; nothing leaves it to the
    //! default of the plugin
    std::optional<bool> enabled;
    //! The other keys: the values of the settings of the plugin, as text
    std::map<std::string, std::string> values;

    bool operator==(const PluginConfig& other) const
    {
        return enabled == other.enabled && values == other.values;
    }
    bool operator!=(const PluginConfig& other) const
    {
        return !(*this == other);
    }
};

//! Whether the text can be the id of a plugin (the name of its directory):
//! lowercase letters, digits, `-` and `_`, at most 64 of them
bool valid_plugin_id(const std::string& text);

struct Config {
    double scale = 1; //!< [display] scale, (0, 16]
    std::string reboot_command =
            default_power_commands(build_system()).reboot; //!< [commands]
    std::string poweroff_command =
            default_power_commands(build_system()).poweroff; //!< [commands]
    //! [commands] suspend and hibernate: without the key the one of the system
    //! (`system_power_commands()`), "" takes the item off the main menu
    std::optional<std::string> suspend_command;
    std::optional<std::string> hibernate_command;
    std::string lock_command = "tiny-lock"; //!< [commands] lock
    std::string lock_auth =
            "auto"; //!< [lock] auth: auto, pam, checker, pwcheck
    std::string lock_pam_service = "tiny-lock"; //!< [lock] pam_service
    //! [lock] delay: minutes from the moment the display is switched off to
    //! the lock (0, 1, 2, 5, 10 or 30); 0 is at once, -1 is `never`, the
    //! default
    int lock_delay_minutes = -1;
    //! [display] off_after: minutes without input to switch the display off
    //! (5, 10, 15, 30 or 60); 0 is `never` (the power saving is switched off),
    //! -1 leaves the X server as it is, the default
    int display_off_minutes = -1;
    int light_from = 7 * 60; //!< [theme] light_from, minutes after 0:00
    int light_to = 19 * 60;  //!< [theme] light_to, minutes after 0:00
    //! [display] dpms: whether the shell sets the time of DPMS in the X server
    //! (the screen is covered by software whatever it says)
    bool display_dpms = true;
    //! [lock] before_sleep: lock the screen before a sleep that the main menu
    //! did not start, such as a closed lid (yes or no, needs logind)
    bool lock_before_sleep = true;
    //! [dock] click_active: minimize (the default; a click on the icon of an
    //! application with one window that has the focus hides it) or focus
    DockClick dock_click = DockClick::Minimize;
    //! [dock] show_desktop: an icon in the dock that hides all the windows
    //! and brings them back (yes or no)
    bool dock_show_desktop = false;
    //! [dock] bar: full (the default), half (the bar as high as a half of the
    //! dock with the icons sticking out above it) or none (only the icons)
    DockBar dock_bar = DockBar::Full;
    std::string
            lock_checker; //!< [lock] checker: path of unix_chkpwd, "" is searched
    std::string
            lock_pwcheck; //!< [lock] pwcheck: path of tiny-lock-pwcheck, "" is the one next to the lock
    std::vector<std::string> terminal = {"xterm", "-e"}; //!< [commands]
    std::string terminal_line = "xterm -e"; //!< the text of `terminal`
    std::string font =
            "DejaVu Sans,sans"; //!< [theme] font, families of fontconfig
    double font_size = 12;      //!< [theme] font_size, points at scale 1
    std::string font_style;     //!< [theme] font_style, "" is the default
    std::string xft_antialias;  //!< [xft] antialias, "" is not set
    std::string xft_hinting;    //!< [xft] hinting, "" is not set
    std::string xft_rgba;       //!< [xft] rgba, "" is not set
    //! [theme] style: dark or light, and for `auto` the one that fits the time
    //! the file was read at (see `style_at()`)
    Variant style = Variant::Dark;
    bool style_auto = false; //!< [theme] style = auto
    //! [panel] style: auto (follows the theme), light or dark
    Look panel_style = Look::Auto;
    //! [dock] style: auto (follows the theme), light or dark
    Look dock_style = Look::Auto;
    //! [lock] style: auto (follows the theme), light or dark
    Look lock_style = Look::Auto;
    //! [launcher] style: auto (follows the theme), light or dark
    Look launcher_style = Look::Auto;
    //! [theme] xsettings: tell GTK and Qt the look (yes or no)
    bool xsettings = true;
    //! [theme] gtk_theme and gtk_theme_dark: the names of the GTK 3 themes that
    //! the programs are told (`Net/ThemeName`) for the light and the dark style
    std::string gtk_theme = "Adwaita";
    std::string gtk_theme_dark = "Adwaita-dark";
    //! [theme] cursor_theme: the name of a cursor theme; "" keeps the one of
    //! the system. Needs libXcursor, else the cursors of the X server stay.
    std::string cursor_theme;
    //! [theme] cursor_size: the size of the cursors in pixels; 0 is the size
    //! of the system
    int cursor_size = 0;
    //! [wallpaper] file, a PNG or JPEG; "" is no wallpaper (`~/` is the home)
    std::string wallpaper_file;
    //! [wallpaper] file is in a file (empty or not). When it is not, the
    //! wallpaper is the default one of the style: see `wallpaper_of()`.
    bool wallpaper_set = false;
    //! [wallpaper] mode, one of `wallpaper_choices()`; "" is fill
    std::string wallpaper_mode;
    //! [panel] clock_format, a `strftime()` format of the clock; "" is no clock
    std::string clock_format = "%A %e %B %R";
    //! [panel] clock_position: left, center (the default) or right
    ClockPosition clock_position = ClockPosition::Center;
    //! [panel] week_start: monday (the default) or sunday, the first column
    //! of the calendar that the clock opens
    WeekStart week_start = WeekStart::Monday;
    //! [panel] notifications: auto (the default: the count is in the panel
    //! when there is any notification), always or never
    NotificationCount notification_count = NotificationCount::Auto;
    //! [panel] order: the ids of the plugins, the one at the edge of the
    //! screen first; `tiny-settings` writes it when a plugin is switched
    std::vector<std::string> panel_order;
    //! [session] autostart: start the applications of the autostart
    //! directories with the session (yes or no)
    bool session_autostart = true;
    //! [session] confirm: ask before the logout, the restart and the shutdown
    //! (yes or no)
    bool session_confirm = false;
    //! [keyboard] layout, variant and options, the names of `setxkbmap`
    //! (`cz,us`, `,qwerty`, `grp:caps_toggle`). With no layout the shell
    //! leaves the keyboard as the system has it.
    std::string keyboard_layout;
    std::string keyboard_variant;
    std::string keyboard_options;
    //! [keyboard] indicator: the layout in use in the panel (yes or no)
    bool keyboard_indicator = false;
    //! [panel] system_tray: the icons of programs in the panel (yes or no)
    bool system_tray = true;
    //! [panel] applications_menu: the button Applications with the menu of
    //! the applications in groups next to the main menu (yes or no)
    bool applications_menu = true;
    //! [monitors] primary: the monitor of the panel and the dock, a number
    //! (as the monitors are numbered), a name of an output or "auto"
    std::string monitor_primary = "auto";
    //! [monitors] secondary: the monitor that `monitor_placement` moves
    std::string monitor_secondary = "auto";
    //! [monitors] placement: where the secondary monitor is, seen from the
    //! primary one; `Keep` leaves the layout of the system alone
    Placement monitor_placement = Placement::Keep;
    //! [dock] mode: autohide (the default), on or off
    DockMode dock_mode = DockMode::AutoHide;
    //! [desktop] hot_corner: what the top left corner of the screen does when
    //! the pointer reaches it: "" (nothing) or the name of an action, one of
    //! `hot_corner_choices()`
    std::string hot_corner;
    //! [dock] favorites: ids of desktop files, `;` between them
    std::vector<std::string> favorites;
    //! [plugin.<id>]: what the user set for a plugin, by its id
    std::map<std::string, PluginConfig> plugins;
    //! Every key of the files as it is written, `{section, key}` to the text
    //! (the sections of the plugins are in `plugins`, not here): what a plugin
    //! reads of the shell
    std::map<std::pair<std::string, std::string>, std::string> raw;
};

//! The power actions whose command the settings name: logind does not take
//! them over
std::set<PowerAction> named_power_commands(const Config& config);

//! The ways the programs draw text, that `[xft]` sets (`Xft.*` of X resources)
enum class XftOption { Antialias, Hinting, Rgba };

//! A value of `[xft]` and the name that a form shows for it
struct XftChoice {
    const char* value;
    const char* label;
};

//! The values of an option, to loop over
struct XftChoices {
    const XftChoice* first;
    const XftChoice* last;

    const XftChoice* begin() const { return first; }
    const XftChoice* end() const { return last; }
    size_t size() const { return static_cast<size_t>(last - first); }
    const XftChoice& operator[](size_t i) const { return first[i]; }
};

/**
 * @short The values that an option of `[xft]` can have.
 *
 * The first one is always "" (not set: the programs keep what the system
 * says), shown as "Default".
 */
XftChoices xft_choices(XftOption option);

//! The key of the option in `[xft]`
const char* xft_key(XftOption option);

//! Whether the text is one of `xft_choices(option)`
bool valid_xft(XftOption option, const std::string& text);

/**
 * @short The values that `[panel] style` and `[dock] style` can have: "" (auto,
 * follows the theme), "light" and "dark", with the names a form shows.
 */
XftChoices look_choices();

//! Whether the text is one of the values of `look_choices()`
bool valid_look_choice(const std::string& text);

/**
 * @short The values that `[theme] style` can have: "" (dark, the default) and
 * "light", with the names a form shows.
 */
XftChoices style_choices();

//! Whether the text is one of the values of `style_choices()`
bool valid_style_choice(const std::string& text);

//! A time of the day, "7:30" or "07:30", in minutes after 0:00
bool parse_day_time(const std::string& text, int& minutes);

//! The minutes as "07:30"
std::string day_time_text(int minutes);

/**
 * @short The times of the day that a form offers for `[theme] light_from` and
 * `light_to`: every half hour, "00:00" to "23:30".
 */
XftChoices day_time_choices();

//! Whether the text is a time of the day (not only one of the offered)
bool valid_day_time_choice(const std::string& text);

/**
 * @short The style that `style = auto` gives at a time of the day: light from
 * `light_from` until `light_to` (after midnight too when `light_to` is the
 * earlier), dark the rest of the day.
 */
Variant style_at(const Config& config, int minutes);

//! The minutes after 0:00 of the local time now
int local_minutes();

/**
 * @short The values that `[dock] mode` can have: "" (autohide, the default),
 * "on" and "off", with the names a form shows.
 */
XftChoices dock_choices();

//! Whether the text is one of the values of `dock_choices()`
bool valid_dock_choice(const std::string& text);

/**
 * @short The values that `[panel] clock_position` can have: "" (center, the
 * default), "left" and "right", with the names a form shows.
 */
XftChoices clock_position_choices();

//! Whether the text is one of `clock_position_choices()` or "center" (the same
//! as "")
bool valid_clock_position_choice(const std::string& text);

//! The values that `[panel] week_start` can have: "" (monday, the default)
//! and sunday
XftChoices week_start_choices();

//! Whether the text is one of `week_start_choices()` or "monday"
bool valid_week_start_choice(const std::string& text);

//! The values that `[panel] notifications` can have: "" (auto, the default),
//! always and never
XftChoices notification_count_choices();

//! Whether the text is one of `notification_count_choices()` or "auto"
bool valid_notification_count_choice(const std::string& text);

/**
 * @short The values that `[dock] bar` can have: "" (full, the default),
 * half and none, with the names a form shows.
 */
XftChoices dock_bar_choices();

//! Whether the text is one of the values of `dock_bar_choices()`
bool valid_dock_bar_choice(const std::string& text);

/**
 * @short The values that `[dock] click_active` can have: "" (minimize, the
 * default) and focus, with the names a form shows.
 */
XftChoices dock_click_choices();

//! Whether the text is "minimize" or one of the values of
//! `dock_click_choices()`
bool valid_dock_click_choice(const std::string& text);

/**
 * @short The values that `[desktop] hot_corner` can have: "" (nothing, the
 * default) and "show-desktop", with the names a form shows.
 */
XftChoices hot_corner_choices();

//! Whether the text is one of the values of `hot_corner_choices()`
bool valid_hot_corner_choice(const std::string& text);

/**
 * @short The values that `[monitors] placement` can have: "" (keep), right,
 * left, above and below, with the names a form shows.
 */
XftChoices placement_choices();

//! Whether the text is one of the values of `placement_choices()`
bool valid_placement_choice(const std::string& text);

/**
 * @short Whether the text is a format of the clock that can be saved.
 *
 * Empty (no clock) or a `strftime()` format without a control character (a
 * line break would break the file).
 */
bool valid_clock_format(const std::string& text);

//! The choices of `[lock] delay` that a form offers: "" is `never` (the
//! default), then at once (0), 1, 2, 5, 10 and 30 minutes
XftChoices lock_delay_choices();

//! Whether the text is one of the values of `lock_delay_choices()`, or "never"
//! (the same as "")
bool valid_lock_delay_choice(const std::string& text);

//! The values of `[lock] delay` in minutes; -1 is never
bool parse_lock_delay(const std::string& text, int& minutes);

//! The choices of `[display] dpms` that a form offers: yes (the default) or no
XftChoices dpms_choices();

//! Whether the text is one of the values of `dpms_choices()`
bool valid_dpms_choice(const std::string& text);

//! The choices of `[display] off_after` that a form offers: "" leaves the
//! server as it is (the default), then `never`, 5, 10, 15, 30 and 60 minutes
XftChoices display_off_choices();

//! Whether the text is one of the values of `display_off_choices()`
bool valid_display_off_choice(const std::string& text);

//! The values of `[display] off_after` in minutes; 0 is never, -1 (an empty
//! text) leaves the X server as it is
bool parse_display_off(const std::string& text, int& minutes);

//! A name of a PAM service: no blanks, no slashes, no control characters
bool valid_pam_service(const std::string& text);

//! A path of a program: not empty, no control characters
bool valid_program_path(const std::string& text);

/**
 * @short The ways a wallpaper covers the screen: fill, center and tile.
 *
 * The first one is "" (the default, fill). The type is the one of the options
 * of `[xft]`, a value and the name that a form shows.
 */
XftChoices wallpaper_choices();

//! Whether the text is one of `wallpaper_choices()` or "fill" (the same as "")
bool valid_wallpaper_mode(const std::string& text);

/**
 * @short The wallpaper that the shell installs for a style: the hazel
 * by day for the light one, the hazel by night for the dark one.
 *
 * It is `backgrounds/tiny-shell/tiny-shell-hazel-<day|night>-1920x1080.jpg` in
 * the first of the data directories that has it; empty when none has (it is not
 * installed).
 */
std::string default_wallpaper(Variant variant,
                              const std::vector<std::string>& data_dirs);

/**
 * @short The wallpaper to draw: `[wallpaper] file` when the configuration has
 * the key (an empty one is no wallpaper), else `default_wallpaper()` of the
 * style.
 */
std::string wallpaper_of(const Config& config, Variant variant,
                         const std::vector<std::string>& data_dirs);

/**
 * @short Whether the text is a file of a wallpaper that can be saved.
 *
 * Empty (no wallpaper) or an absolute path (or `~/...`) without a control
 * character, because the program that draws it starts in another directory.
 * Whether the
 * file exists is not checked: it can be on a disk that is not mounted yet.
 */
bool valid_wallpaper_file(const std::string& text);

/**
 * @short The scale from the text of a setting.
 *
 * Nothing when the text (blanks at both ends are ignored) is not a number
 * above 0 and up to 16.
 */
std::optional<double> parse_scale(const std::string& text);

//! The scales that a form offers, with the names in percent ("1.25" is
//! "125 %"); the file may have any other scale
XftChoices scale_choices();

//! The scale from a text in percent: "1.75" is "175 %", the text itself when
//! it is not a scale
std::string scale_label(const std::string& text);

//! The limits of the size of the font, in points
constexpr double min_font_size = 4;
constexpr double max_font_size = 96;

/**
 * @short The size of the font from the text of a setting.
 *
 * Nothing when the text (blanks at both ends are ignored) is not a number from
 * `min_font_size` to `max_font_size`.
 */
std::optional<double> parse_font_size(const std::string& text);

/**
 * @short Whether the text is a style of a font that can be saved.
 *
 * Empty (the default style) or a name without a control character, like
 * "Bold Italic".
 */
bool valid_font_style(const std::string& text);

/**
 * @short Whether the text is a name of a font that can be saved.
 *
 * It is not empty (blanks at both ends are ignored) and has no control
 * character. Whether the family is installed is not checked: fontconfig
 * gives a font that is close when it is not.
 */
bool valid_font(const std::string& text);

/**
 * @short The files to read, the one with the lowest priority first.
 *
 * `tiny-shell.ini` in every directory of the XDG configuration directories
 * (`$XDG_CONFIG_DIRS`, `/etc/xdg` by default), then the one of the user
 * (`$XDG_CONFIG_HOME`, `~/.config` by default). Pass the values of the
 * variables, null or empty means unset.
 */
std::vector<std::string> config_files(const char* config_home,
                                      const char* config_dirs,
                                      const char* home);

/**
 * @short The file of the user, the one that tiny-shell writes.
 *
 * `tiny-shell.ini` in `$XDG_CONFIG_HOME` (or `$HOME/.config`), empty when
 * neither is known. It is the last of `config_files`.
 */
std::string user_config_file(const char* config_home, const char* home);

//! The text of a configuration file and its name for the messages
struct ConfigSource {
    std::string name;
    std::string text;
};

/**
 * @short Settings from the texts of the files, layered in the order given
 * (a later one wins).
 *
 * A line or a value that is wrong is described in `problems` (a line with the
 * name of its source) and the default is kept, or the value of a source with
 * a lower priority. Keys that are not known are ignored, so a file can be
 * shared with a newer version.
 */
Config parse_config(const std::vector<ConfigSource>& sources,
                    std::vector<std::string>* problems = nullptr);

/// Read the files (a file that is missing is not an error), see `parse_config`.
Config load_config(const std::vector<std::string>& files,
                   std::vector<std::string>* problems = nullptr);

/**
 * @short Whether `loaded` has a scale or a font that `current` does not have.
 *
 * These are applied only when the shell starts: a reload does not change
 * them.
 */
bool restart_settings_differ(const Config& current, const Config& loaded);

/**
 * @short The settings that a running shell has after it reads the files
 * again: `loaded`, with the scale and the font as `current` has them.
 */
Config reloaded_config(const Config& current, Config loaded);

//! A value of the ini file to write
struct IniValue {
    std::string section;
    std::string key;
    std::string value;
    bool remove = false; //!< the key is taken out of the file instead
};

/**
 * @short Write values to the file of the user.
 *
 * The file is made again from the values it has (a comment is lost, a line
 * that was wrong is gone), with the given ones set (or taken out). It is written to a
 * temporary file first and renamed, so a failure leaves the old file. A name
 * or a value that would break the file (a line break, an empty key, `=` in a
 * key, `]` in a section) is refused and nothing is written. Returns false and
 * tells why in `error`, when it is given.
 */
bool save_values(const std::string& file, const std::vector<IniValue>& values,
                 std::string* error = nullptr);

/**
 * @short Write the favorite applications to the file of the user.
 *
 * Sets `[dock] favorites` the way `save_values` does.
 */
bool save_favorites(const std::string& file,
                    const std::vector<std::string>& favorites,
                    std::string* error = nullptr);

} // namespace tiny::wm
