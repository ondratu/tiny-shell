#include "app/settings_form.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <iterator>
#include <utility>

#include <X11/keysym.h>

#include "app/command_page.h"
#include "ini.h"
#include "style.h"
#include "wm/config.h"
#include "wm/cursor_theme.h"
#include "wm/gtk_theme.h"
#include "xdg/desktop_entry.h"
#include "xdg/mime_apps.h"

namespace tiny::app {

namespace {

bool inside(const Rect& r, int x, int y)
{
    return x >= r.x && y >= r.y && x < r.x + r.width && y < r.y + r.height;
}

//! The letters of ASCII in lower case, the other bytes as they are
char lower(char c)
{
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

//! Whether a name has the text in it, the case of ASCII letters is ignored
bool matches(const std::string& name, const std::string& query)
{
    return std::search(name.begin(), name.end(), query.begin(), query.end(),
                       [](char a, char b) { return lower(a) == lower(b); }) !=
           name.end();
}

bool equal_names(const std::string& a, const std::string& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](char x, char y) { return lower(x) == lower(y); });
}

//! A typed text without the control characters (Return, Tab, Escape...)
std::string printable(const std::string& text)
{
    std::string rv;
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte >= 0x20 && byte != 0x7f) {
            rv += c;
        }
    }
    return rv;
}

//! A size without the zeros that a number would have at the end ("12", "9.5")
std::string size_text(double size)
{
    char text[32];
    snprintf(text, sizeof text, "%g", size);
    return text;
}

//! The rows of the Appearance that the picture of the wallpaper takes
constexpr size_t thumbnail_rows = 3;

//! All the fields, in the order of `SettingsForm::Field` (the order of the
//! texts and of the targets)
constexpr SettingsForm::Field fields[] = {
        SettingsForm::Field::Font,
        SettingsForm::Field::Size,
        SettingsForm::Field::Style,
        SettingsForm::Field::Terminal,
        SettingsForm::Field::Scale,
        SettingsForm::Field::Antialias,
        SettingsForm::Field::Hinting,
        SettingsForm::Field::Rgba,
        SettingsForm::Field::Wallpaper,
        SettingsForm::Field::WallpaperMode,
        SettingsForm::Field::ClockFormat,
        SettingsForm::Field::Dock,
        SettingsForm::Field::PrimaryMonitor,
        SettingsForm::Field::SecondaryMonitor,
        SettingsForm::Field::MonitorPlacement,
        SettingsForm::Field::LockDelay,
        SettingsForm::Field::DisplayOff,
        SettingsForm::Field::DisplayDpms,
        SettingsForm::Field::Theme,
        SettingsForm::Field::LightFrom,
        SettingsForm::Field::LightTo,
        SettingsForm::Field::PanelStyle,
        SettingsForm::Field::DockStyle,
        SettingsForm::Field::DockBar,
        SettingsForm::Field::DockClick,
        SettingsForm::Field::DockDesktop,
        SettingsForm::Field::LockStyle,
        SettingsForm::Field::LauncherStyle,
        SettingsForm::Field::SessionAutostart,
        SettingsForm::Field::SessionConfirm,
        SettingsForm::Field::SessionPrograms,
        SettingsForm::Field::KeyboardLayouts,
        SettingsForm::Field::KeyboardSwitch,
        SettingsForm::Field::KeyboardShortcuts,
        SettingsForm::Field::KeyboardIndicator,
        SettingsForm::Field::Plugins,
        SettingsForm::Field::CursorTheme,
        SettingsForm::Field::CursorSize,
        SettingsForm::Field::SystemTray,
        SettingsForm::Field::ApplicationsMenu,
        SettingsForm::Field::LockBeforeSleep,
        SettingsForm::Field::Xsettings,
        SettingsForm::Field::GtkTheme,
        SettingsForm::Field::GtkThemeDark,
        SettingsForm::Field::HotCorner,
        SettingsForm::Field::ClockPosition,
        SettingsForm::Field::WeekStart,
        SettingsForm::Field::Notifications,
        SettingsForm::Field::Commands,
        SettingsForm::Field::FileManager,
        SettingsForm::Field::WebBrowser,
        SettingsForm::Field::ImageViewer};

} // namespace

SettingsForm::WindowSize SettingsForm::start_size(double scale, int form_height,
                                                  int min_height,
                                                  int screen_width,
                                                  int screen_height)
{
    // the height at the scale 1, and the width
    constexpr int start_height = 600;
    constexpr int start_width = 560;
    const int wanted_width = tiny::scaled(start_width, scale);
    const int width = std::min(wanted_width, screen_width);
    // a screen that is lower than the form: the rest scrolls (with room for
    // the title bar and the panel)
    const int height =
            std::min(std::max(tiny::scaled(start_height, scale), form_height),
                     std::max(min_height, screen_height * 80 / 100));
    // (the least width is never more than the screen lets the window be)
    return {width, height, std::min(width, wanted_width * 9 / 10), min_height};
}

std::optional<SettingsForm::Key> SettingsForm::key_for(unsigned long keysym,
                                                       bool shift)
{
    if (keysym == XK_Tab && shift) {
        return Key::BackTab;
    }
    static const std::pair<unsigned long, Key> keys[] = {
            {XK_Up, Key::Up},          {XK_Down, Key::Down},
            {XK_Left, Key::Left},      {XK_Right, Key::Right},
            {XK_Delete, Key::Delete},  {XK_KP_Delete, Key::Delete},
            {XK_Page_Up, Key::PageUp}, {XK_Page_Down, Key::PageDown},
            {XK_Home, Key::Home},      {XK_End, Key::End},
            {XK_Return, Key::Return},  {XK_KP_Enter, Key::Return},
            {XK_BackSpace, Key::Back}, {XK_Escape, Key::Escape},
            {XK_Tab, Key::Tab},        {XK_ISO_Left_Tab, Key::BackTab}};
    for (const auto& [code, key] : keys) {
        if (keysym == code) {
            return key;
        }
    }
    return std::nullopt;
}

std::optional<SettingsForm::Key>
SettingsForm::section_key_for(unsigned long keysym, bool shift)
{
    if (keysym != XK_Page_Down && keysym != XK_Page_Up && keysym != XK_Tab &&
        keysym != XK_ISO_Left_Tab) {
        return std::nullopt;
    }
    const bool back =
            keysym == XK_Page_Up || keysym == XK_ISO_Left_Tab || shift;
    return back ? Key::PrevSection : Key::NextSection;
}

SettingsForm::Metrics SettingsForm::Metrics::scaled(double factor)
{
    Metrics m;
    m.margin = tiny::scaled(m.margin, factor);
    m.sidebar_width = tiny::scaled(m.sidebar_width, factor);
    m.padding = tiny::scaled(m.padding, factor);
    m.label_width = tiny::scaled(m.label_width, factor);
    m.row_height = tiny::scaled(m.row_height, factor);
    m.row_gap = tiny::scaled(m.row_gap, factor);
    m.note_height = tiny::scaled(m.note_height, factor);
    m.button_width = tiny::scaled(m.button_width, factor);
    m.choose_width = tiny::scaled(m.choose_width, factor);
    m.text_size = tiny::scaled(m.text_size, factor);
    return m;
}

SettingsForm::SettingsForm(const Values& initial,
                           std::vector<std::string> families,
                           const Metrics& metrics, StylesFn styles_of):
    fields_{TextField(initial.font),
            TextField(initial.size),
            TextField(initial.style),
            TextField(initial.terminal),
            TextField(initial.scale),
            TextField(initial.antialias),
            TextField(initial.hinting),
            TextField(initial.rgba),
            TextField(initial.wallpaper),
            TextField(initial.wallpaper_mode),
            TextField(initial.clock_format),
            TextField(initial.dock),
            TextField(initial.primary_monitor),
            TextField(initial.secondary_monitor),
            TextField(initial.monitor_placement),
            TextField(initial.lock_delay),
            TextField(initial.display_off),
            TextField(initial.display_dpms),
            TextField(initial.theme),
            TextField(initial.light_from),
            TextField(initial.light_to),
            TextField(initial.panel_style),
            TextField(initial.dock_style),
            TextField(initial.dock_bar),
            TextField(initial.dock_click),
            TextField(initial.dock_desktop),
            TextField(initial.lock_style),
            TextField(initial.launcher_style),
            TextField(initial.session_autostart),
            TextField(initial.session_confirm),
            TextField(),
            TextField(),
            TextField(initial.keyboard_switch),
            TextField(),
            TextField(initial.keyboard_indicator),
            TextField(),
            TextField(initial.cursor_theme),
            TextField(initial.cursor_size),
            TextField(initial.system_tray),
            TextField(initial.applications_menu),
            TextField(initial.lock_before_sleep),
            TextField(initial.xsettings),
            TextField(initial.gtk_theme),
            TextField(initial.gtk_theme_dark),
            TextField(initial.hot_corner),
            TextField(initial.clock_position),
            TextField(initial.week_start),
            TextField(initial.notifications),
            TextField(),
            TextField(initial.file_manager),
            TextField(initial.web_browser),
            TextField(initial.image_viewer)},
    styles_of_(std::move(styles_of)),
    all_(std::move(families)),
    shown_(all_),
    commands_(command_page(initial)),
    metrics_(metrics)
{
    metrics_.row_height = std::max(1, metrics_.row_height);
    metrics_.scroll_step = std::max(1, metrics_.scroll_step);
}

void SettingsForm::resize(int width, int height)
{
    width_ = std::max(1, width);
    height_ = std::max(1, height);
    first_ = std::min(first_, max_first());
    reveal();
    scroll_ = std::clamp(scroll_, 0, max_scroll());
    follow_focus();
    follow_section();
}

int SettingsForm::max_sidebar_scroll() const
{
    return std::max(0, 2 * metrics_.margin +
                               static_cast<int>(section_count) *
                                       metrics_.row_height -
                               height_);
}

Rect SettingsForm::sidebar_thumb() const
{
    const int most = max_sidebar_scroll();
    if (most <= 0) {
        return {0, 0, 0, 0};
    }
    const int total = height_ + most;
    const int bar =
            std::max(metrics_.row_height / 2, height_ * height_ / total);
    const int y = (height_ - bar) * sidebar_scroll_ / most;
    const int w = std::max(2, metrics_.row_height / 10);
    return {metrics_.sidebar_width - w - 2, y, w, bar};
}

void SettingsForm::follow_section()
{
    const int top =
            metrics_.margin + static_cast<int>(section_) * metrics_.row_height;
    const int bottom = top + metrics_.row_height;
    // the margin shows too, so the first and the last item are not at the edge
    if (top - sidebar_scroll_ < metrics_.margin) {
        sidebar_scroll_ = top - metrics_.margin;
    } else if (bottom + metrics_.margin - sidebar_scroll_ > height_) {
        sidebar_scroll_ = bottom + metrics_.margin - height_;
    }
    sidebar_scroll_ = std::clamp(sidebar_scroll_, 0, max_sidebar_scroll());
}

int SettingsForm::min_height() const
{
    // one row with its note over the message and the buttons; the panel with
    // the sections scrolls
    const int one_row = metrics_.margin + metrics_.row_height +
                        metrics_.note_height + metrics_.row_gap;
    const int footer =
            metrics_.margin + 2 * metrics_.row_height + 2 * metrics_.row_gap;
    return one_row + footer;
}

int SettingsForm::content_height() const
{
    const auto rows = static_cast<int>(
            section_fields(section_).size() +
            (section_ == Section::Appearance ? thumbnail_rows : 0));
    return metrics_.margin + rows * row_pitch(section_) - metrics_.row_gap;
}

int SettingsForm::max_scroll() const
{
    if (view_ != View::Form) {
        return 0;
    }
    return std::max(0, content_height() - footer_rect().y);
}

void SettingsForm::follow_focus()
{
    if (view_ != View::Form) {
        return;
    }
    const int top = row_top(focus_);
    const int bottom = top + metrics_.row_height + metrics_.note_height;
    if (top - scroll_ < metrics_.margin) {
        scroll_ = std::max(0, top - metrics_.margin);
    } else if (bottom - scroll_ > footer_rect().y) {
        scroll_ = bottom - footer_rect().y;
    }
    scroll_ = std::clamp(scroll_, 0, max_scroll());
}

int SettingsForm::form_height() const
{
    // the rows of the longest section, the message of a row and the buttons
    int longest = 0;
    for (size_t i = 0; i < section_count; ++i) {
        const auto section = static_cast<Section>(i);
        const auto rows = static_cast<int>(
                section_fields(section).size() +
                (section == Section::Appearance ? thumbnail_rows : 0));
        longest = std::max(longest, rows * row_pitch(section));
    }
    return 2 * metrics_.margin + longest + 2 * metrics_.row_height +
           metrics_.row_gap;
}

int SettingsForm::row_pitch(Section section) const
{
    return metrics_.row_height + metrics_.row_gap +
           (section_has_notes(section) ? metrics_.note_height : 0);
}

SettingsForm::Values SettingsForm::values() const
{
    Values rv = {text(Field::Font),
                 text(Field::Terminal),
                 text(Field::Scale),
                 text(Field::Size),
                 text(Field::Style),
                 text(Field::Antialias),
                 text(Field::Hinting),
                 text(Field::Rgba),
                 text(Field::Wallpaper),
                 text(Field::WallpaperMode),
                 text(Field::ClockFormat),
                 text(Field::Dock),
                 text(Field::PrimaryMonitor),
                 text(Field::SecondaryMonitor),
                 text(Field::MonitorPlacement),
                 text(Field::LockDelay),
                 text(Field::DisplayOff),
                 text(Field::DisplayDpms),
                 text(Field::Theme),
                 text(Field::LightFrom),
                 text(Field::LightTo),
                 text(Field::PanelStyle),
                 text(Field::DockStyle),
                 text(Field::DockBar),
                 text(Field::DockClick),
                 text(Field::DockDesktop),
                 text(Field::LockStyle),
                 text(Field::LauncherStyle),
                 text(Field::SessionAutostart),
                 text(Field::SessionConfirm),
                 text(Field::KeyboardSwitch),
                 text(Field::KeyboardIndicator),
                 text(Field::CursorTheme),
                 text(Field::CursorSize),
                 text(Field::SystemTray),
                 text(Field::ApplicationsMenu),
                 text(Field::LockBeforeSleep),
                 text(Field::Xsettings),
                 text(Field::GtkTheme),
                 text(Field::GtkThemeDark),
                 text(Field::HotCorner),
                 text(Field::ClockPosition),
                 text(Field::WeekStart),
                 text(Field::Notifications)};
    rv.file_manager = text(Field::FileManager);
    rv.web_browser = text(Field::WebBrowser);
    rv.image_viewer = text(Field::ImageViewer);
    read_command_page(commands_, rv);
    return rv;
}

// The sections

const char* SettingsForm::section_title(Section section)
{
    switch (section) {
        case Section::Appearance:
            return "Appearance";
        case Section::Fonts:
            return "Fonts";
        case Section::PanelDock:
            return "Panel & Dock";
        case Section::Displays:
            return "Displays";
        case Section::Power:
            return "Power";
        case Section::Security:
            return "Security";
        case Section::Session:
            return "Session";
        case Section::Keyboard:
            return "Keyboard";
        case Section::Plugins:
            return "Plugins";
        case Section::Applications:
            break;
    }
    return "Applications";
}

const char* SettingsForm::section_icon(Section section)
{
    switch (section) {
        case Section::Appearance:
            return "preferences-desktop-appearance";
        case Section::Fonts:
            return "preferences-desktop-font";
        case Section::PanelDock:
            return "user-desktop";
        case Section::Displays:
            return "preferences-desktop-display";
        case Section::Keyboard:
            return "input-keyboard";
        case Section::Power:
            return "battery-full";
        case Section::Applications:
            return "view-app-grid";
        case Section::Session:
            return "preferences-system-session";
        case Section::Security:
            return "system-lock-screen";
        case Section::Plugins:
            break;
    }
    return "application-x-addon";
}

const std::vector<SettingsForm::Field>&
SettingsForm::section_fields(Section section)
{
    static const std::vector<Field> fonts = {Field::Font,    Field::Size,
                                             Field::Style,   Field::Antialias,
                                             Field::Hinting, Field::Rgba};
    static const std::vector<Field> appearance = {
            Field::Theme,         Field::LightFrom, Field::LightTo,
            Field::PanelStyle,    Field::DockStyle, Field::DockBar,
            Field::LauncherStyle, Field::Wallpaper, Field::WallpaperMode,
            Field::CursorTheme,   Field::CursorSize};
    static const std::vector<Field> panel = {
            Field::Dock,          Field::DockClick,        Field::DockDesktop,
            Field::ClockFormat,   Field::ClockPosition,    Field::WeekStart,
            Field::Notifications, Field::ApplicationsMenu, Field::SystemTray,
            Field::HotCorner};
    static const std::vector<Field> displays = {
            Field::Scale, Field::PrimaryMonitor, Field::SecondaryMonitor,
            Field::MonitorPlacement};
    // TODO: the battery (what happens on low charge, power saver) goes here
    // when the shell can read it; Power is the place for it
    static const std::vector<Field> power = {
            Field::DisplayOff, Field::DisplayDpms, Field::Commands};
    static const std::vector<Field> security = {
            Field::LockDelay, Field::LockBeforeSleep, Field::LockStyle};
    static const std::vector<Field> applications = {
            Field::Terminal,    Field::FileManager, Field::WebBrowser,
            Field::ImageViewer, Field::Xsettings,   Field::GtkTheme,
            Field::GtkThemeDark};
    static const std::vector<Field> session = {Field::SessionAutostart,
                                               Field::SessionPrograms,
                                               Field::SessionConfirm};
    static const std::vector<Field> keyboard = {
            Field::KeyboardLayouts, Field::KeyboardSwitch,
            Field::KeyboardIndicator, Field::KeyboardShortcuts};
    static const std::vector<Field> plugins = {Field::Plugins};
    switch (section) {
        case Section::Appearance:
            return appearance;
        case Section::Fonts:
            return fonts;
        case Section::PanelDock:
            return panel;
        case Section::Displays:
            return displays;
        case Section::Power:
            return power;
        case Section::Security:
            return security;
        case Section::Session:
            return session;
        case Section::Keyboard:
            return keyboard;
        case Section::Plugins:
            return plugins;
        case Section::Applications:
            break;
    }
    return applications;
}

SettingsForm::Section SettingsForm::section_of(Field field)
{
    for (size_t i = 0; i < section_count; ++i) {
        const auto section = static_cast<Section>(i);
        const std::vector<Field>& list = section_fields(section);
        if (std::find(list.begin(), list.end(), field) != list.end()) {
            return section;
        }
    }
    return Section::Applications;
}

void SettingsForm::set_section(Section section)
{
    if (section == section_) {
        return;
    }
    section_ = section;
    focus_ = section_fields(section).front();
    pressed_ = NoTarget;
    scroll_ = 0;
    show_section();
    follow_section();
}

void SettingsForm::show_section()
{
    view_ = View::Form;
    if (section_ == Section::Plugins && plugins_supported_) {
        view_ = View::Plugins;
        selected_ = 0;
        first_ = 0;
    }
}

//! The keys while the panel with the sections has the keyboard
bool SettingsForm::sidebar_key(Key pressed)
{
    const auto last = section_count - 1;
    const auto at = static_cast<size_t>(section_);
    switch (pressed) {
        case Key::Up:
        case Key::PrevSection:
            step_section(Key::PrevSection);
            return true;
        case Key::Down:
        case Key::NextSection:
            step_section(Key::NextSection);
            return true;
        case Key::Home:
        case Key::PageUp:
            set_section(static_cast<Section>(0));
            return at != 0;
        case Key::End:
        case Key::PageDown:
            set_section(static_cast<Section>(last));
            return at != last;
        case Key::Tab:
        case Key::Right:
        case Key::Return:
            sidebar_focus_ = false;
            focus_ = section_fields(section_).front();
            return true;
        case Key::BackTab:
        case Key::Left:
            // the last field of the form, like the way round of Tab
            sidebar_focus_ = false;
            if (view_ == View::Form) {
                focus_ = section_fields(section_).back();
            }
            return true;
        case Key::Escape:
            result_ = Result::Cancelled;
            return true;
        case Key::Back:
        case Key::Delete:
            break;
    }
    return false;
}

void SettingsForm::step_section(Key pressed)
{
    const size_t step = pressed == Key::NextSection ? 1 : section_count - 1;
    set_section(static_cast<Section>((static_cast<size_t>(section_) + step) %
                                     section_count));
}

const char* SettingsForm::hint(Field field)
{
    switch (field) {
        case Field::ClockPosition:
            return "Where the clock is in the panel.";
        case Field::WeekStart:
            return "The first day of the week in the calendar that a click "
                   "on the clock opens.";
        case Field::Notifications:
            return "When the count of the notifications is in the panel: "
                   "auto shows it when there are some.";
        case Field::ClockFormat:
            return "A strftime format, e.g. %A %e %B %R; empty hides the "
                   "clock.";
        case Field::Scale:
            return "The size of the shell and of the programs that follow "
                   "its DPI; it applies after the next login.";
        case Field::CursorTheme:
            return "The pointer of the shell and the programs, from "
                   "~/.icons and icons/.";
        case Field::CursorSize:
            return "In pixels; the pointer changes as soon as you save.";
        case Field::Dock:
            return "Auto-hide: hidden under a window, the bottom edge shows "
                   "it.";
        case Field::Theme:
            return "Automatic follows the two times below.";
        case Field::LightFrom:
            return "With Automatic, the light style begins at this time.";
        case Field::LightTo:
            return "With Automatic, the dark style begins at this time.";
        case Field::PanelStyle:
        case Field::DockStyle:
        case Field::LockStyle:
        case Field::LauncherStyle:
            return "Or stay light or dark in any theme.";
        case Field::DockBar:
            return "Half height: the icons stick out above the bar; or none.";
        case Field::DockClick:
            return "A click on the application that has the focus hides its "
                   "window.";
        case Field::DockDesktop:
            return "An icon in the dock hides all the windows; a click on it "
                   "brings them back.";
        case Field::PrimaryMonitor:
            return "The monitor of the panel and the dock; the numbers are "
                   "on the screens.";
        case Field::SecondaryMonitor:
            return "The monitor that Position moves.";
        case Field::MonitorPlacement:
            return "Where the secondary monitor is, seen from the primary "
                   "one (runs xrandr).";
        case Field::Terminal:
            return "The program and its arguments, e.g. xterm -e.";
        case Field::FileManager:
            return "Opens folders; other programs use it too.";
        case Field::WebBrowser:
            return "Opens links and pages; other programs use it too.";
        case Field::ImageViewer:
            return "Opens pictures; other programs use it too.";
        case Field::SystemTray:
            return "The icons of programs; No when another tray runs.";
        case Field::ApplicationsMenu:
            return "The applications in groups, next to the main menu.";
        case Field::Xsettings:
            return "GTK and Qt programs get the theme and the font.";
        case Field::GtkTheme:
            return "The GTK 3 theme of the programs when the style is light; "
                   "it must be installed.";
        case Field::GtkThemeDark:
            return "The same when the style is dark, e.g. adw-gtk3-dark.";
        case Field::HotCorner:
            return "The pointer in the top left corner of the screen; Super "
                   "+ D does it too.";
        case Field::SessionPrograms:
            return "Return or Space opens the list of the programs.";
        case Field::KeyboardLayouts:
            return "Return or Space opens the list of the layouts.";
        case Field::KeyboardShortcuts:
            return "Return or Space shows the keys of the shell.";
        case Field::Plugins:
            return "Return or Space opens the list of the plugins.";
        case Field::Commands:
            return "Return or Space opens the commands.";
        case Field::KeyboardSwitch:
            return "The keyboard changes as soon as you save.";
        case Field::Wallpaper:
            return "The full path of a PNG or JPEG file.";
        default:
            break;
    }
    return "";
}

const char* SettingsForm::note(Field field)
{
    switch (field) {
        case Field::DisplayOff:
            return "Turns the display off after this time without input. "
                   "Unchanged keeps the setting of the X server.";
        case Field::DisplayDpms:
            return "The X server switches the display off as well. No leaves "
                   "DPMS alone, for drivers where it does nothing or hangs.";
        case Field::SessionAutostart:
            return "Starts the programs of ~/.config/autostart and "
                   "/etc/xdg/autostart when you log in.";
        case Field::SessionPrograms:
            return "Which programs of the autostart start: the ones of the "
                   "system and your own.";
        case Field::KeyboardLayouts:
            return "The layouts to switch between, up to four; the first one "
                   "is used at the start. System default leaves them alone.";
        case Field::KeyboardSwitch:
            return "The keys that switch to the next layout; it needs two "
                   "layouts.";
        case Field::KeyboardIndicator:
            return "The layout in use is in the panel; a click on it opens a "
                   "menu of the layouts.";
        case Field::KeyboardShortcuts:
            return "The keys of the shell and what they do (not editable).";
        case Field::Plugins:
            return "This build has no Lua, so plugins do not run. You can "
                   "still switch them off or remove your own.";
        case Field::SessionConfirm:
            return "A dialog with a countdown before Logout, Restart and "
                   "Shutdown. Programs are asked to close either way.";
        case Field::LockDelay:
            return "Locks the screen this long after the display turns off "
                   "(see Power). Immediately locks it as the display goes off.";
        case Field::Commands:
            return "What Lock Screen, Restart, Shutdown, Suspend and "
                   "Hibernate of the main menu run.";
        case Field::LockBeforeSleep:
            return "Locks before a sleep the main menu did not start, such "
                   "as a closed lid. Needs logind.";
        default:
            break;
    }
    return "";
}

bool SettingsForm::section_has_notes(Section section)
{
    const std::vector<Field>& list = section_fields(section);
    return std::any_of(list.begin(), list.end(),
                       [](Field f) { return *note(f) != '\0'; });
}

bool SettingsForm::is_choice(Field field)
{
    return field == Field::Scale || field == Field::Antialias ||
           field == Field::Hinting || field == Field::Rgba ||
           field == Field::WallpaperMode || field == Field::Dock ||
           field == Field::Theme || field == Field::LightFrom ||
           field == Field::LightTo || field == Field::PanelStyle ||
           field == Field::DockStyle || field == Field::DockBar ||
           field == Field::DockClick || field == Field::DockDesktop ||
           field == Field::LockStyle || field == Field::LauncherStyle ||
           field == Field::PrimaryMonitor || field == Field::SecondaryMonitor ||
           field == Field::MonitorPlacement || field == Field::LockDelay ||
           field == Field::DisplayOff || field == Field::DisplayDpms ||
           field == Field::SessionAutostart || field == Field::SessionConfirm ||
           field == Field::KeyboardSwitch ||
           field == Field::KeyboardIndicator || field == Field::CursorTheme ||
           field == Field::CursorSize || field == Field::SystemTray ||
           field == Field::ApplicationsMenu ||
           field == Field::LockBeforeSleep || field == Field::Xsettings ||
           field == Field::GtkTheme || field == Field::GtkThemeDark ||
           field == Field::HotCorner || field == Field::ClockPosition ||
           field == Field::WeekStart || field == Field::Notifications ||
           field == Field::FileManager || field == Field::WebBrowser ||
           field == Field::ImageViewer;
}

//! Open the list that the focused field opens
void SettingsForm::open_field_list()
{
    switch (focus_) {
        case Field::KeyboardLayouts:
            open_layouts();
            break;
        case Field::KeyboardShortcuts:
            open_shortcuts();
            break;
        case Field::Plugins:
            open_plugins();
            break;
        case Field::Commands:
            open_commands();
            break;
        default:
            open_programs();
            break;
    }
}

bool SettingsForm::opens_list(Field field)
{
    return *button_label(field) != '\0' && field != Field::Font;
}

const char* SettingsForm::button_label(Field field)
{
    switch (field) {
        case Field::Font:
        case Field::KeyboardLayouts:
            return "Choose…";
        case Field::SessionPrograms:
        case Field::Commands:
            return "Edit…";
        case Field::KeyboardShortcuts:
            return "Show";
        case Field::Plugins:
            return "Manage…";
        default:
            break;
    }
    return "";
}

std::string SettingsForm::summary(Field field) const
{
    switch (field) {
        case Field::SessionPrograms:
            return programs_summary();
        case Field::KeyboardLayouts:
            return layouts_summary();
        case Field::KeyboardShortcuts:
            return shortcuts_summary();
        case Field::Plugins: // the field is there only when they can't run
            return "Not supported";
        case Field::Commands:
            return commands_summary();
        default:
            break;
    }
    return "";
}

void SettingsForm::set_applications(Field field, std::vector<AppOption> options)
{
    if (field == Field::FileManager || field == Field::WebBrowser ||
        field == Field::ImageViewer) {
        applications_[static_cast<size_t>(field) -
                      static_cast<size_t>(Field::FileManager)] =
                std::move(options);
    }
}

void SettingsForm::set_cursor_themes(std::vector<std::string> names)
{
    cursor_themes_ = std::move(names);
}

void SettingsForm::set_gtk_themes(std::vector<std::string> names)
{
    gtk_themes_ = std::move(names);
}

void SettingsForm::set_monitors(const wm::Monitors& monitors)
{
    monitor_options_ = {{"", "Auto"}};
    for (size_t i = 0; i < monitors.size(); ++i) {
        const wm::Monitor& m = monitors[i];
        monitor_options_.emplace_back(
                m.name.empty() ? std::to_string(i + 1) : m.name,
                std::to_string(i + 1) + ": " +
                        (m.name.empty() ? std::string("screen") : m.name) +
                        " " + std::to_string(m.area.width) + "x" +
                        std::to_string(m.area.height));
    }
}

std::string SettingsForm::monitor_value(const wm::Monitors& monitors,
                                        const std::string& spec)
{
    const auto found = wm::find_monitor(monitors, spec);
    if (!found) {
        return spec == "auto" ? "" : spec;
    }
    return monitors[*found].name.empty() ? std::to_string(*found + 1)
                                         : monitors[*found].name;
}

std::vector<std::pair<std::string, std::string>>
SettingsForm::options_of(Field field) const
{
    if (field == Field::PrimaryMonitor || field == Field::SecondaryMonitor) {
        return monitor_options_;
    }
    std::vector<std::pair<std::string, std::string>> options;
    if (field == Field::CursorTheme) {
        options.emplace_back("", "System default");
        for (const std::string& name : cursor_themes_) {
            options.emplace_back(name, name);
        }
    }
    if (field == Field::Scale) {
        for (const wm::XftChoice& c : wm::scale_choices()) {
            options.emplace_back(c.value, c.label);
        }
        // a scale of the file that the list does not have stays choosable;
        // "1.0" is the 100 % of the list
        const std::string& now = text(field);
        if (const auto scale = wm::parse_scale(now)) {
            const auto same = std::find_if(
                    options.begin(), options.end(), [&](const auto& o) {
                        return wm::parse_scale(o.first) == scale;
                    });
            if (same != options.end()) {
                same->first = now;
            } else {
                options.emplace_back(now, wm::scale_label(now));
            }
        }
        return options;
    }
    if (field == Field::FileManager || field == Field::WebBrowser ||
        field == Field::ImageViewer) {
        options = applications_[static_cast<size_t>(field) -
                                static_cast<size_t>(Field::FileManager)];
        // nothing is chosen, or the choice of the file is not in the list
        // (it does not list the type, or it is not installed any more)
        const std::string& now = text(field);
        if (std::none_of(options.begin(), options.end(),
                         [&](const auto& o) { return o.first == now; })) {
            options.insert(options.begin(), {now, now.empty() ? "None" : now});
        }
        return options;
    }
    if (field == Field::GtkTheme || field == Field::GtkThemeDark) {
        // the theme of GTK that is built in has no directory, so the default
        // is always in the list; so is a value of the file that is not found
        const std::string builtin = default_choice(field);
        options.emplace_back(builtin, builtin);
        for (const std::string& name : gtk_themes_) {
            if (name != builtin) {
                options.emplace_back(name, name);
            }
        }
        const std::string& now = text(field);
        if (std::none_of(options.begin(), options.end(),
                         [&](const auto& o) { return o.first == now; })) {
            options.emplace_back(now, now);
        }
        return options;
    }
    if (field == Field::CursorTheme || field == Field::CursorSize) {
        if (field == Field::CursorSize) {
            for (const wm::XftChoice& c : wm::cursor_size_choices()) {
                options.emplace_back(c.value, c.label);
            }
        }
        // a value of the file that the list does not have stays choosable
        const std::string& now = text(field);
        if (std::none_of(options.begin(), options.end(),
                         [&](const auto& o) { return o.first == now; })) {
            options.emplace_back(now, now);
        }
        return options;
    }
    for (const wm::XftChoice& c : choices_of(field)) {
        options.emplace_back(c.value, c.label);
    }
    return options;
}

wm::XftChoices SettingsForm::choices_of(Field field)
{
    if (field == Field::Dock) {
        return wm::dock_choices();
    }
    if (field == Field::DockBar) {
        return wm::dock_bar_choices();
    }
    if (field == Field::DockClick) {
        return wm::dock_click_choices();
    }
    if (field == Field::HotCorner) {
        return wm::hot_corner_choices();
    }
    if (field == Field::ClockPosition) {
        return wm::clock_position_choices();
    }
    if (field == Field::WeekStart) {
        return wm::week_start_choices();
    }
    if (field == Field::Notifications) {
        return wm::notification_count_choices();
    }
    if (field == Field::KeyboardSwitch) {
        return wm::keyboard_switch_choices();
    }
    if (field == Field::Theme) {
        return wm::style_choices();
    }
    if (field == Field::LightFrom || field == Field::LightTo) {
        return wm::day_time_choices();
    }
    if (field == Field::PanelStyle || field == Field::DockStyle ||
        field == Field::LockStyle || field == Field::LauncherStyle) {
        return wm::look_choices();
    }
    if (field == Field::MonitorPlacement) {
        return wm::placement_choices();
    }
    if (field == Field::LockDelay) {
        return wm::lock_delay_choices();
    }
    if (field == Field::DisplayOff) {
        return wm::display_off_choices();
    }
    if (field == Field::DisplayDpms || field == Field::SessionAutostart ||
        field == Field::SessionConfirm || field == Field::KeyboardIndicator ||
        field == Field::SystemTray || field == Field::ApplicationsMenu ||
        field == Field::LockBeforeSleep || field == Field::Xsettings ||
        field == Field::DockDesktop) {
        return wm::dpms_choices(); // yes or no
    }
    return field == Field::WallpaperMode ? wm::wallpaper_choices()
                                         : wm::xft_choices(xft_option(field));
}

wm::XftOption SettingsForm::xft_option(Field field)
{
    switch (field) {
        case Field::Antialias:
            return wm::XftOption::Antialias;
        case Field::Hinting:
            return wm::XftOption::Hinting;
        default:
            break;
    }
    return wm::XftOption::Rgba;
}

std::string SettingsForm::choice_label(Field field) const
{
    for (const auto& option : options_of(field)) {
        if (text(field) == option.first) {
            return option.second;
        }
    }
    return text(field);
}

const TextField& SettingsForm::field(Field field) const
{
    return fields_[static_cast<size_t>(field)];
}

TextField& SettingsForm::field_ref(Field field)
{
    return fields_[static_cast<size_t>(field)];
}

std::string SettingsForm::problem(Field field) const
{
    const std::string& value = text(field);
    switch (field) {
        case Field::Font:
            return wm::valid_font(value)
                           ? ""
                           : "The font must be the name of a font family.";
        case Field::Size:
            return wm::parse_font_size(value)
                           ? ""
                           : "The size must be a number from 4 to 96.";
        case Field::Style:
            return wm::valid_font_style(value)
                           ? ""
                           : "The style must be a name without line breaks.";
        case Field::Terminal:
            return xdg::split_exec(value).empty()
                           ? "The terminal must be a program with arguments."
                           : "";
        case Field::FileManager:
        case Field::WebBrowser:
        case Field::ImageViewer:
            return value.empty() || xdg::valid_desktop_id(value)
                           ? ""
                           : "Choose one of the programs that are offered.";
        case Field::Antialias:
        case Field::Hinting:
        case Field::Rgba:
            return wm::valid_xft(xft_option(field), value)
                           ? ""
                           : "Choose one of the values that are offered.";
        case Field::Wallpaper:
            return wm::valid_wallpaper_file(value)
                           ? ""
                           : "The wallpaper must be a path without line "
                             "breaks.";
        case Field::WallpaperMode:
            return wm::valid_wallpaper_mode(value)
                           ? ""
                           : "Choose one of the values that are offered.";
        case Field::Dock:
            return wm::valid_dock_choice(value)
                           ? ""
                           : "Choose one of the values that are offered.";
        case Field::HotCorner:
            return wm::valid_hot_corner_choice(value)
                           ? ""
                           : "Choose one of the values that are offered.";
        case Field::ClockPosition:
            return wm::valid_clock_position_choice(value)
                           ? ""
                           : "Choose one of the values that are offered.";
        case Field::WeekStart:
            return wm::valid_week_start_choice(value)
                           ? ""
                           : "Choose one of the values that are offered.";
        case Field::Notifications:
            return wm::valid_notification_count_choice(value)
                           ? ""
                           : "Choose one of the values that are offered.";
        case Field::DockBar:
            return wm::valid_dock_bar_choice(value)
                           ? ""
                           : "Choose one of the values that are offered.";
        case Field::DockClick:
            return wm::valid_dock_click_choice(value)
                           ? ""
                           : "Choose one of the values that are offered.";
        case Field::Theme:
            return wm::valid_style_choice(value)
                           ? ""
                           : "Choose one of the values that are offered.";
        case Field::LightFrom:
        case Field::LightTo: {
            if (!wm::valid_day_time_choice(value)) {
                return "Use a time like 07:30.";
            }
            int from = 0;
            int to = 0;
            if (wm::parse_day_time(text(Field::LightFrom), from) &&
                wm::parse_day_time(text(Field::LightTo), to) && from == to) {
                return "The light and the dark style cannot begin at the "
                       "same time.";
            }
            return "";
        }
        case Field::PanelStyle:
        case Field::DockStyle:
        case Field::LockStyle:
        case Field::LauncherStyle:
            return wm::valid_look_choice(value)
                           ? ""
                           : "Choose one of the values that are offered.";
        case Field::LockDelay:
            return wm::valid_lock_delay_choice(value)
                           ? ""
                           : "Choose one of the values that are offered.";
        case Field::DisplayOff:
            return wm::valid_display_off_choice(value)
                           ? ""
                           : "Choose one of the values that are offered.";
        case Field::SessionPrograms: // not a text
        case Field::KeyboardLayouts:
        case Field::KeyboardShortcuts:
        case Field::Plugins:
        case Field::Commands:
            return "";
        case Field::KeyboardSwitch:
            return wm::valid_keyboard_switch(value)
                           ? ""
                           : "Choose one of the values that are offered.";
        case Field::DisplayDpms:
        case Field::SessionAutostart:
        case Field::SessionConfirm:
        case Field::KeyboardIndicator:
        case Field::SystemTray:
        case Field::ApplicationsMenu:
        case Field::LockBeforeSleep:
        case Field::Xsettings:
        case Field::DockDesktop:
            return wm::valid_dpms_choice(value)
                           ? ""
                           : "Choose one of the values that are offered.";
        case Field::MonitorPlacement:
            return wm::valid_placement_choice(value)
                           ? ""
                           : "Choose one of the values that are offered.";
        case Field::PrimaryMonitor:
        case Field::SecondaryMonitor:
            return wm::valid_monitor_spec(value)
                           ? ""
                           : "A monitor is auto, a number or an output name "
                             "without blanks.";
        case Field::GtkTheme:
        case Field::GtkThemeDark:
            return wm::valid_gtk_theme(value)
                           ? ""
                           : "The name of a GTK theme has no slash.";
        case Field::CursorTheme:
            return value.empty() || wm::valid_cursor_theme(value)
                           ? ""
                           : "The name of a cursor theme has no slash.";
        case Field::CursorSize:
            return wm::valid_cursor_size(value)
                           ? ""
                           : "The size of the pointer is a number of pixels, "
                             "1 to 256.";
        case Field::ClockFormat:
            return wm::valid_clock_format(value)
                           ? ""
                           : "The clock format must be a text without line "
                             "breaks.";
        case Field::Scale:
            break;
    }
    return wm::parse_scale(value)
                   ? ""
                   : "The scale must be a number above 0, up to 16.";
}

std::string SettingsForm::problem() const
{
    for (const Field f : fields) {
        std::string what = problem(f);
        if (!what.empty()) {
            return what;
        }
    }
    return "";
}

SettingsForm::Values SettingsForm::clean_values() const
{
    const auto clean = [](const std::string& value) {
        return std::string(trim(value));
    };
    const Values v = values();
    // the clock format keeps its blanks: they are part of the format
    Values rv = {clean(v.font),
                 clean(v.terminal),
                 clean(v.scale),
                 clean(v.size),
                 clean(v.style),
                 clean(v.antialias),
                 clean(v.hinting),
                 clean(v.rgba),
                 clean(v.wallpaper),
                 clean(v.wallpaper_mode),
                 v.clock_format,
                 clean(v.dock),
                 clean(v.primary_monitor),
                 clean(v.secondary_monitor),
                 clean(v.monitor_placement),
                 clean(v.lock_delay),
                 clean(v.display_off),
                 clean(v.display_dpms),
                 clean(v.theme),
                 clean(v.light_from),
                 clean(v.light_to),
                 clean(v.panel_style),
                 clean(v.dock_style),
                 clean(v.dock_bar),
                 clean(v.dock_click),
                 clean(v.dock_desktop),
                 clean(v.lock_style),
                 clean(v.launcher_style),
                 clean(v.session_autostart),
                 clean(v.session_confirm),
                 clean(v.keyboard_switch),
                 clean(v.keyboard_indicator),
                 clean(v.cursor_theme),
                 clean(v.cursor_size),
                 clean(v.system_tray),
                 clean(v.applications_menu),
                 clean(v.lock_before_sleep),
                 clean(v.xsettings),
                 clean(v.gtk_theme),
                 clean(v.gtk_theme_dark),
                 clean(v.hot_corner),
                 clean(v.clock_position),
                 clean(v.week_start),
                 clean(v.notifications)};
    for (const auto member : {&Values::lock_command, &Values::reboot_command,
                              &Values::poweroff_command, &Values::suspend_item,
                              &Values::suspend_command, &Values::hibernate_item,
                              &Values::hibernate_command, &Values::file_manager,
                              &Values::web_browser, &Values::image_viewer}) {
        rv.*member = clean(v.*member);
    }
    return rv;
}

void SettingsForm::reject(const std::string& message)
{
    result_ = Result::Editing;
    status_ = message;
}

int SettingsForm::shift(const TextField& field, int room) const
{
    if (!measure_) {
        return 0;
    }
    const int before = measure_(field.text().substr(0, field.cursor()));
    return std::min(0, room - before);
}

// The form: the rows of the fields, then the message and the buttons

//! The place of a field in its section, from the top (0 is the first)
static int row_of(SettingsForm::Field field)
{
    const std::vector<SettingsForm::Field>& list =
            SettingsForm::section_fields(SettingsForm::section_of(field));
    const auto row = static_cast<int>(
            std::find(list.begin(), list.end(), field) - list.begin());
    // the picture of the wallpaper is over its path
    const auto wallpaper =
            static_cast<int>(std::find(list.begin(), list.end(),
                                       SettingsForm::Field::Wallpaper) -
                             list.begin());
    return SettingsForm::section_of(field) ==
                                   SettingsForm::Section::Appearance &&
                           row >= wallpaper
                   ? row + static_cast<int>(thumbnail_rows)
                   : row;
}

Rect SettingsForm::sidebar_rect() const
{
    return {0, 0, metrics_.sidebar_width, height_};
}

Rect SettingsForm::section_rect(Section section) const
{
    return {0,
            metrics_.margin + static_cast<int>(section) * metrics_.row_height -
                    sidebar_scroll_,
            metrics_.sidebar_width, metrics_.row_height};
}

int SettingsForm::row_top(Field field) const
{
    return metrics_.margin + row_of(field) * row_pitch(section_of(field));
}

Rect SettingsForm::label_rect(Field field) const
{
    const int y = row_top(field) - scroll_;
    return {metrics_.sidebar_width + metrics_.margin, y, metrics_.label_width,
            metrics_.row_height};
}

Rect SettingsForm::field_rect(Field field) const
{
    const Rect label = label_rect(field);
    const int x = label.x + metrics_.label_width;
    // the button of the field is at its end
    const int reserved = *button_label(field) != '\0'
                                 ? metrics_.choose_width + metrics_.row_gap
                                 : 0;
    return {x, label.y, std::max(1, width_ - x - metrics_.margin - reserved),
            metrics_.row_height};
}

Rect SettingsForm::note_rect(Field field) const
{
    const Rect r = field_rect(field);
    // under the button too
    return {r.x, r.y + r.height + metrics_.row_gap / 4,
            std::max(1, width_ - r.x - metrics_.margin),
            metrics_.note_height - metrics_.row_gap / 4};
}

Rect SettingsForm::button_rect(Field field) const
{
    return {width_ - metrics_.margin - metrics_.choose_width,
            label_rect(field).y, metrics_.choose_width, metrics_.row_height};
}

Rect SettingsForm::choose_rect() const
{
    return button_rect(Field::Font);
}

Rect SettingsForm::thumbnail_rect() const
{
    // the rows between the style of the launcher and the wallpaper
    const Rect first = field_rect(Field::LauncherStyle);
    const Rect after = field_rect(Field::Wallpaper);
    const int y = first.y + first.height + metrics_.row_gap;
    return {first.x, y, first.width,
            std::max(1, after.y - metrics_.row_gap - y)};
}

Rect SettingsForm::message_rect() const
{
    // over the buttons: the problem, or the hint when nothing is wrong
    const int x = metrics_.sidebar_width + metrics_.margin;
    return {x, save_rect().y - metrics_.row_gap - metrics_.row_height,
            std::max(1, width_ - x - metrics_.margin), metrics_.row_height};
}

Rect SettingsForm::footer_rect() const
{
    const int top = message_rect().y - metrics_.row_gap;
    return {metrics_.sidebar_width, top,
            std::max(1, width_ - metrics_.sidebar_width),
            std::max(1, height_ - top)};
}

Rect SettingsForm::form_thumb() const
{
    const int most = max_scroll();
    if (most <= 0) {
        return {0, 0, 0, 0};
    }
    const int shown = footer_rect().y;
    const int total = shown + most;
    const int bar = std::max(metrics_.row_height / 2, shown * shown / total);
    const int y = (shown - bar) * scroll_ / most;
    const int w = std::max(2, metrics_.row_height / 10);
    return {width_ - w - 1, y, w, bar};
}

Rect SettingsForm::save_rect() const
{
    return {width_ - metrics_.margin - metrics_.button_width,
            height_ - metrics_.margin - metrics_.row_height,
            metrics_.button_width, metrics_.row_height};
}

Rect SettingsForm::cancel_rect() const
{
    Rect r = save_rect();
    r.x -= metrics_.row_gap + metrics_.button_width;
    return r;
}

// The list of fonts: the search field, the rows, the preview, the controls

int SettingsForm::rows_top() const
{
    // the section has no title over its list: the panel names it
    return view_ == View::Plugins && shows_sidebar()
                   ? metrics_.margin
                   : 2 * metrics_.margin + metrics_.row_height;
}

int SettingsForm::controls_top() const
{
    return save_rect().y - metrics_.row_gap - metrics_.row_height;
}

Rect SettingsForm::search_rect() const
{
    return {metrics_.margin, metrics_.margin,
            std::max(1, width_ - 2 * metrics_.margin), metrics_.row_height};
}

Rect SettingsForm::preview_rect() const
{
    const int height = metrics_.preview_rows * metrics_.row_height;
    return {metrics_.margin, controls_top() - metrics_.row_gap - height,
            std::max(1, width_ - 2 * metrics_.margin), height};
}

Rect SettingsForm::size_label_rect() const
{
    return {metrics_.margin, controls_top(), metrics_.label_width,
            metrics_.row_height};
}

Rect SettingsForm::size_rect() const
{
    return {metrics_.margin + metrics_.label_width, controls_top(),
            metrics_.button_width, metrics_.row_height};
}

Rect SettingsForm::style_label_rect() const
{
    const Rect size = size_rect();
    return {size.x + size.width + metrics_.row_gap, size.y,
            metrics_.label_width, metrics_.row_height};
}

Rect SettingsForm::style_rect() const
{
    const Rect label = style_label_rect();
    const int x = label.x + label.width;
    return {x, label.y, std::max(1, width_ - metrics_.margin - x),
            metrics_.row_height};
}

size_t SettingsForm::visible_rows() const
{
    const int bottom =
            (view_ == View::Picker ? preview_rect().y : message_rect().y) -
            metrics_.row_gap;
    const int rows = (bottom - rows_top()) / metrics_.row_height;
    return static_cast<size_t>(std::max(1, rows));
}

Rect SettingsForm::row_rect(size_t index) const
{
    const auto n = static_cast<int>(index) - static_cast<int>(first_);
    const int x = view_ == View::Plugins && shows_sidebar()
                          ? metrics_.sidebar_width
                          : 0;
    return {x, rows_top() + n * metrics_.row_height, std::max(1, width_ - x),
            metrics_.row_height};
}

Rect SettingsForm::plugin_button_rect(size_t index) const
{
    const Rect row = row_rect(index);
    const int gap = row.height / 10;
    return {row.x + row.width - metrics_.margin - metrics_.button_width,
            row.y + gap, metrics_.button_width, row.height - 2 * gap};
}

int SettingsForm::plugin_origin_width(int room, int name, int origin)
{
    return std::max(0, std::min(origin, std::max(room / 3, room - name)));
}

std::string SettingsForm::plugins_problem() const
{
    if (!status_.empty()) {
        return status_;
    }
    if (selected_ < plugins_.size() && !plugins_[selected_].reason.empty()) {
        return plugins_[selected_].reason;
    }
    return shows_sidebar() ? problem()
                           : "This build has no Lua: the plugins do not run.";
}

size_t SettingsForm::max_first() const
{
    const size_t rows = visible_rows();
    return list_size() > rows ? list_size() - rows : 0;
}

void SettingsForm::reveal()
{
    const size_t rows = visible_rows();
    if (selected_ < first_) {
        first_ = selected_;
    } else if (selected_ >= first_ + rows) {
        first_ = selected_ + 1 - rows;
    }
}

const std::string& SettingsForm::preview_family() const
{
    static const std::string none;
    return selected_ < shown_.size() ? shown_[selected_] : none;
}

double SettingsForm::preview_size() const
{
    if (const auto size = wm::parse_font_size(pick_size_.text())) {
        return *size;
    }
    return wm::parse_font_size(text(Field::Size)).value_or(12);
}

const char* SettingsForm::preview_text()
{
    return "Lorem ipsum dolor sit amet, consectetur adipiscing elit.";
}

std::string SettingsForm::pick_problem() const
{
    return wm::parse_font_size(pick_size_.text())
                   ? ""
                   : "The size must be a number from 4 to 96.";
}

void SettingsForm::refresh_styles()
{
    pick_styles_.clear();
    const std::string& family = preview_family();
    if (styles_of_ && !family.empty()) {
        auto found = styles_cache_.find(family);
        if (found == styles_cache_.end()) {
            found = styles_cache_.emplace(family, styles_of_(family)).first;
        }
        pick_styles_ = found->second;
    }
    // a style that the family does not have is the default one
    if (std::find(pick_styles_.begin(), pick_styles_.end(), pick_style_) ==
        pick_styles_.end()) {
        pick_style_.clear();
    }
}

bool SettingsForm::select(size_t index)
{
    if (list_size() == 0) {
        return false;
    }
    index = std::min(index, list_size() - 1);
    const size_t old_first = first_;
    const size_t old = selected_;
    selected_ = index;
    reveal();
    if (selected_ != old && view_ == View::Picker) {
        refresh_styles();
    }
    return selected_ != old || first_ != old_first;
}

void SettingsForm::search(const std::string& query)
{
    shown_.clear();
    for (const std::string& name : all_) {
        if (matches(name, query)) {
            shown_.push_back(name);
        }
    }
    selected_ = 0;
    first_ = 0;
    refresh_styles();
}

void SettingsForm::open_picker()
{
    view_ = View::Picker;
    pane_ = Pane::Search;
    pick_size_.set_text(text(Field::Size));
    pick_style_ = text(Field::Style);
    search_.set_text("");
    search("");
    // the family of the font field is where the list starts
    const std::string current(trim(text(Field::Font)));
    const auto found = std::find_if(shown_.begin(), shown_.end(),
                                    [&](const std::string& name) {
                                        return equal_names(name, current);
                                    });
    if (found != shown_.end()) {
        select(static_cast<size_t>(found - shown_.begin()));
    }
    // the style of the form belongs to this family, so it is kept
    pick_style_ = text(Field::Style);
    refresh_styles();
}

bool SettingsForm::choose()
{
    if (!pick_problem().empty()) {
        return false;
    }
    if (!shown_.empty()) {
        field_ref(Field::Font).set_text(shown_[selected_]);
        field_ref(Field::Size).set_text(std::string(trim(pick_size_.text())));
        field_ref(Field::Style).set_text(pick_style_);
        status_.clear();
    }
    close_picker();
    return true;
}

void SettingsForm::close_picker()
{
    view_ = View::Form;
    section_ = Section::Fonts; // the picker is opened from there
    focus_ = Field::Font;
    pressed_ = NoTarget;
}

std::string SettingsForm::programs_summary() const
{
    if (programs_.empty()) {
        return "None found";
    }
    const auto on = std::count_if(programs_.begin(), programs_.end(),
                                  [](const Program& p) { return p.enabled; });
    return std::to_string(on) + " on, " +
           std::to_string(static_cast<long>(programs_.size()) - on) + " off";
}

void SettingsForm::open_programs()
{
    view_ = View::Programs;
    programs_before_ = programs_;
    selected_ = 0;
    first_ = 0;
}

void SettingsForm::open_plugins()
{
    if (plugins_supported_) {
        set_section(Section::Plugins);
        return;
    }
    view_ = View::Plugins;
    plugins_before_ = plugins_;
    selected_ = 0;
    first_ = 0;
}

//! Show the settings of the selected plugin, as a list
void SettingsForm::open_plugin_settings()
{
    if (selected_ >= plugins_.size() || plugins_[selected_].specs.empty()) {
        return;
    }
    plugin_row_ = selected_;
    plugin_first_ = first_;
    page_values_before_ = page().values;
    view_ = View::PluginSettings;
    selected_ = 0;
    first_ = 0;
    status_.clear();
    load_page_edit();
}

//! The typed value of the selected setting goes to the field of the cursor
void SettingsForm::load_page_edit()
{
    if (shows_page() && page_typed()) {
        page_edit_.set_text(page().values[selected_]);
        page_edit_.end();
    }
}

bool SettingsForm::page_typed() const
{
    if (!shows_page() ||
        (view_ == View::PluginSettings && plugin_row_ >= plugins_.size()) ||
        selected_ >= page().specs.size()) {
        return false;
    }
    const plugin::SettingType type = page().specs[selected_].type;
    return type == plugin::SettingType::Text ||
           type == plugin::SettingType::Number;
}

std::string SettingsForm::page_problem() const
{
    if (view_ != View::Commands && plugin_row_ >= plugins_.size()) {
        return "";
    }
    const PluginRow& row = page();
    for (size_t i = 0; i < row.specs.size() && i < row.values.size(); ++i) {
        if (!page_value_valid(i)) {
            return "The setting " + row.specs[i].label + " is not valid.";
        }
    }
    return "";
}

bool SettingsForm::page_value_valid(size_t row) const
{
    // a command with a tab is one the shell runs: it must not block the page
    return view_ == View::Commands ||
           plugin::valid_setting_value(page().specs[row], page().values[row]);
}

std::string SettingsForm::placeholder(size_t row) const
{
    if (view_ != View::Commands || row >= commands_.specs.size() ||
        !commands_.values[row].empty() ||
        commands_.specs[row].type != plugin::SettingType::Text) {
        return "";
    }
    return commands_.specs[row].fallback;
}

std::string SettingsForm::commands_summary() const
{
    const size_t set = commands_set(commands_);
    return set == 0 ? "Automatic" : std::to_string(set) + " set";
}

void SettingsForm::set_system_commands(const Values& system)
{
    app::set_system_commands(commands_, system);
}

void SettingsForm::open_commands()
{
    view_ = View::Commands;
    page_values_before_ = commands_.values;
    selected_ = 0;
    first_ = 0;
    status_.clear();
    load_page_edit();
}

void SettingsForm::open_layouts()
{
    view_ = View::Layouts;
    layouts_before_ = layouts_;
    find_.clear();
    selected_ = 0;
    // the first chosen layout is the one to start at
    const auto first =
            std::find_if(layouts_.begin(), layouts_.end(),
                         [](const Layout& l) { return l.order == 1; });
    if (first != layouts_.end()) {
        selected_ = static_cast<size_t>(first - layouts_.begin());
    }
    first_ = 0;
    reveal();
}

void SettingsForm::open_shortcuts()
{
    view_ = View::Shortcuts;
    selected_ = 0;
    first_ = 0;
}

//! Show the form again, at the field that opened the list
void SettingsForm::close_list(bool keep)
{
    switch (view_) {
        case View::Programs:
            if (!keep) {
                programs_ = programs_before_;
            }
            section_ = Section::Session;
            focus_ = Field::SessionPrograms;
            break;
        case View::Plugins:
            if (!keep) {
                plugins_ = plugins_before_;
            }
            section_ = Section::Plugins;
            focus_ = Field::Plugins;
            break;
        case View::PluginSettings:
            // back to the list of the plugins, where the plugin is selected
            if (keep && !page_problem().empty()) {
                status_ = "Not kept: " + page_problem();
                return;
            }
            if (!keep) {
                page_ref().values = page_values_before_;
            }
            view_ = View::Plugins;
            selected_ = plugin_row_;
            // the window may have changed while the settings showed
            first_ = std::min(plugin_first_, max_first());
            reveal();
            status_.clear();
            pressed_ = NoTarget;
            return;
        case View::Commands:
            if (!keep) {
                commands_.values = page_values_before_;
            }
            section_ = Section::Power;
            focus_ = Field::Commands;
            status_.clear();
            break;
        case View::Layouts:
            if (!keep) {
                layouts_ = layouts_before_;
            }
            section_ = Section::Keyboard;
            focus_ = Field::KeyboardLayouts;
            break;
        case View::Shortcuts:
            section_ = Section::Keyboard;
            focus_ = Field::KeyboardShortcuts;
            break;
        case View::Picker:
        case View::Form:
            return;
    }
    view_ = View::Form;
    pressed_ = NoTarget;
}

void SettingsForm::close_programs(bool keep)
{
    if (view_ == View::Programs) {
        close_list(keep);
    }
}

void SettingsForm::close_plugins(bool keep)
{
    // the section itself is not closed
    if (view_ == View::Plugins && !shows_sidebar()) {
        close_list(keep);
    }
}

void SettingsForm::close_commands(bool keep)
{
    if (view_ == View::Commands) {
        close_list(keep);
    }
}

void SettingsForm::close_layouts(bool keep)
{
    if (view_ == View::Layouts) {
        close_list(keep);
    }
}

void SettingsForm::close_shortcuts()
{
    if (view_ == View::Shortcuts) {
        close_list(true);
    }
}

size_t SettingsForm::list_size() const
{
    switch (view_) {
        case View::Programs:
            return programs_.size();
        case View::Plugins:
            return plugins_.size();
        case View::PluginSettings:
        case View::Commands:
            return page().specs.size();
        case View::Layouts:
            return layouts_.size();
        case View::Shortcuts:
            return shortcuts_.size();
        case View::Picker:
        case View::Form:
            break;
    }
    return shown_.size();
}

//! Switch the selected program; false when it can't be switched
bool SettingsForm::switch_program()
{
    if (selected_ >= programs_.size() || !programs_[selected_].reason.empty()) {
        return false;
    }
    programs_[selected_].enabled = !programs_[selected_].enabled;
    return true;
}

//! Switch the selected plugin; false when it can't be switched
bool SettingsForm::switch_plugin()
{
    if (selected_ >= plugins_.size()) {
        return false;
    }
    PluginRow& row = plugins_[selected_];
    if (!row.reason.empty() || row.remove) {
        return false;
    }
    row.enabled = !row.enabled;
    status_.clear();
    return true;
}

//! Mark the selected plugin to be removed (or take the mark back); only a
//! plugin of the user can be removed
bool SettingsForm::remove_plugin()
{
    if (selected_ >= plugins_.size() || !plugins_[selected_].user) {
        return false;
    }
    plugins_[selected_].remove = !plugins_[selected_].remove;
    status_.clear();
    return true;
}

//! The next value (or the previous one) of the selected setting that is
//! chosen; false for a setting that is typed
bool SettingsForm::page_step(int direction)
{
    PluginRow& row = page_ref();
    if (selected_ >= row.specs.size()) {
        return false;
    }
    const plugin::SettingSpec& spec = row.specs[selected_];
    std::string& value = row.values[selected_];
    if (spec.type == plugin::SettingType::Toggle) {
        value = value == "yes" ? "no" : "yes";
        status_.clear();
        return true;
    }
    if (spec.type != plugin::SettingType::Choice || spec.choices.empty()) {
        return false;
    }
    const auto n = static_cast<long>(spec.choices.size());
    const auto found = std::find_if(
            spec.choices.begin(), spec.choices.end(),
            [&](const plugin::SettingChoice& c) { return c.value == value; });
    const auto at =
            found == spec.choices.end() ? 0 : found - spec.choices.begin();
    value = spec.choices[static_cast<size_t>((at + direction + n) % n)].value;
    status_.clear();
    return true;
}

//! The text of the setting that is typed changed: it is the value
bool SettingsForm::page_edited(bool changed)
{
    if (changed) {
        page_ref().values[selected_] = page_edit_.text();
        if (view_ == View::Commands) {
            command_edited(commands_, selected_);
        }
        status_.clear();
    }
    return changed;
}

//! The keys of the list of the plugins
bool SettingsForm::plugins_key(Key pressed)
{
    switch (pressed) {
        case Key::Return:
            if (shows_sidebar()) {
                return request_save();
            }
            close_list(true);
            return true;
        case Key::Escape:
            if (shows_sidebar()) {
                result_ = Result::Cancelled;
                return true;
            }
            close_list(false);
            return true;
        case Key::NextSection:
        case Key::PrevSection:
            if (!shows_sidebar()) {
                return false;
            }
            step_section(pressed);
            return true;
        case Key::Left:
        case Key::BackTab:
            if (!shows_sidebar()) {
                return false;
            }
            sidebar_focus_ = true;
            return true;
        case Key::Up:
            if (shows_sidebar() && selected_ == 0) {
                sidebar_focus_ = true;
                return true;
            }
            return list_key(pressed);
        case Key::Right: // the arrow of the settings
            if (selected_ < plugins_.size() &&
                !plugins_[selected_].specs.empty()) {
                open_plugin_settings();
                return true;
            }
            return false;
        case Key::Delete:
        case Key::Back:
            return remove_plugin();
        default:
            return list_key(pressed);
    }
}

//! The keys of a page of settings (of a plugin, or the commands): the rows
//! that are chosen go through their values, the ones that are typed have a
//! cursor
bool SettingsForm::page_key(Key pressed)
{
    const bool typed = page_typed();
    switch (pressed) {
        case Key::Return:
            close_list(true);
            return true;
        case Key::Escape:
            close_list(false);
            return true;
        case Key::Tab:
        case Key::BackTab: {
            const size_t n = list_size();
            const bool changed =
                    select(pressed == Key::Tab ? (selected_ + 1) % n
                                               : (selected_ + n - 1) % n);
            load_page_edit();
            return changed || n > 1;
        }
        case Key::Up:
        case Key::Down:
        case Key::PageUp:
        case Key::PageDown: {
            const bool changed = list_key(pressed);
            load_page_edit();
            return changed;
        }
        case Key::Home:
        case Key::End:
            if (typed) {
                return pressed == Key::Home ? page_edit_.home()
                                            : page_edit_.end();
            }
            {
                const bool changed = list_key(pressed);
                load_page_edit();
                return changed;
            }
        case Key::Left:
        case Key::Right:
            if (typed) {
                return pressed == Key::Left ? page_edit_.left()
                                            : page_edit_.right();
            }
            return page_step(pressed == Key::Left ? -1 : 1);
        case Key::Back:
        case Key::Delete:
            if (typed) {
                return page_edited(pressed == Key::Back ? page_edit_.backspace()
                                                        : page_edit_.erase());
            }
            return false;
        case Key::NextSection:
        case Key::PrevSection:
            return false;
    }
    return false;
}

//! Choose or drop the selected layout. The chosen ones are numbered in the
//! order they were chosen; false when it is the fifth one (the keyboard has
//! four groups).
bool SettingsForm::switch_layout()
{
    if (selected_ >= layouts_.size()) {
        return false;
    }
    Layout& row = layouts_[selected_];
    if (row.order == 0) {
        const auto chosen = static_cast<size_t>(
                std::count_if(layouts_.begin(), layouts_.end(),
                              [](const Layout& l) { return l.order != 0; }));
        if (chosen >= wm::max_keyboard_layouts) {
            return false;
        }
        row.order = chosen + 1;
        return true;
    }
    const size_t dropped = row.order;
    row.order = 0;
    for (Layout& other : layouts_) {
        if (other.order > dropped) {
            --other.order;
        }
    }
    return true;
}

bool SettingsForm::switch_row()
{
    switch (view_) {
        case View::Programs:
            return switch_program();
        case View::Plugins:
            return switch_plugin();
        case View::PluginSettings:
        case View::Commands:
            return page_step(1);
        case View::Layouts:
            return switch_layout();
        default:
            return false;
    }
}

void SettingsForm::set_layouts(std::vector<wm::KeyboardLayout> known,
                               const std::vector<wm::KeyboardLayout>& chosen)
{
    layouts_.clear();
    const auto same = [](const wm::KeyboardLayout& a,
                         const wm::KeyboardLayout& b) {
        return a.id == b.id && a.variant == b.variant;
    };
    for (const wm::KeyboardLayout& one : chosen) {
        if (std::none_of(known.begin(), known.end(),
                         [&](const auto& k) { return same(k, one); })) {
            known.push_back(one); // the file has what the system does not
        }
    }
    layouts_.reserve(known.size());
    for (wm::KeyboardLayout& one : known) {
        const auto found =
                std::find_if(chosen.begin(), chosen.end(),
                             [&](const auto& c) { return same(c, one); });
        layouts_.push_back(
                {std::move(one),
                 found == chosen.end()
                         ? 0
                         : static_cast<size_t>(found - chosen.begin()) + 1});
    }
}

std::vector<wm::KeyboardLayout> SettingsForm::layouts() const
{
    std::vector<wm::KeyboardLayout> chosen(wm::max_keyboard_layouts);
    size_t count = 0;
    for (const Layout& row : layouts_) {
        if (row.order != 0 && row.order <= chosen.size()) {
            chosen[row.order - 1] = row.layout;
            count = std::max(count, row.order);
        }
    }
    chosen.resize(count);
    return chosen;
}

std::string SettingsForm::shortcuts_summary() const
{
    return std::to_string(shortcuts_.size()) + " shortcuts";
}

std::string SettingsForm::layouts_summary() const
{
    std::string summary;
    for (const wm::KeyboardLayout& one : layouts()) {
        summary += (summary.empty() ? "" : ", ") + one.id +
                   (one.variant.empty() ? "" : "(" + one.variant + ")");
    }
    return summary.empty() ? "System default" : summary;
}

//! Select the first name that begins with what was typed (letters of any
//! case); false when there is none
bool SettingsForm::find_layout()
{
    const auto lower = [](std::string text) {
        for (char& c : text) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return text;
    };
    const std::string wanted = lower(find_);
    for (size_t i = 0; i < layouts_.size(); ++i) {
        if (lower(layouts_[i].layout.name).rfind(wanted, 0) == 0) {
            select(i); // it can be selected already: still found
            return true;
        }
    }
    return false;
}

//! Return keeps what was done in the list, Escape takes it back (the first
//! Escape clears what was typed to find a layout)
bool SettingsForm::list_view_key(Key pressed)
{
    if (view_ == View::Layouts) {
        if (pressed == Key::Back) {
            if (find_.empty()) {
                return false;
            }
            do { // a whole character of UTF-8
                find_.pop_back();
            } while (!find_.empty() &&
                     (static_cast<unsigned char>(find_.back()) & 0xC0) == 0x80);
            if (!find_.empty()) {
                find_layout();
            }
            return true;
        }
        if (pressed == Key::Escape && !find_.empty()) {
            find_.clear();
            return true;
        }
        if (pressed != Key::Return && pressed != Key::Escape) {
            find_.clear(); // the arrows start a new search
        }
    }
    switch (pressed) {
        case Key::Return:
            close_list(true);
            return true;
        case Key::Escape:
            close_list(false);
            return true;
        default:
            return list_key(pressed);
    }
}

// The input

size_t SettingsForm::target_at(int x, int y) const
{
    if (shows_sidebar()) {
        for (size_t i = 0; i < section_count; ++i) {
            if (inside(section_rect(static_cast<Section>(i)), x, y)) {
                return SectionAppearance + i;
            }
        }
    }
    if (view_ != View::Form && view_ != View::Picker) {
        if (inside(cancel_rect(), x, y)) {
            return CancelButton;
        }
        if (inside(save_rect(), x, y)) {
            return SaveButton;
        }
        const int bottom = message_rect().y - metrics_.row_gap;
        if (x < row_rect(first_).x || y < rows_top() || y >= bottom) {
            return NoTarget;
        }
        const size_t row = first_ + static_cast<size_t>((y - rows_top()) /
                                                        metrics_.row_height);
        return row < list_size() && row < first_ + visible_rows()
                       ? FirstRow + row
                       : NoTarget;
    }
    if (view_ == View::Picker) {
        if (inside(search_rect(), x, y)) {
            return SearchBox;
        }
        if (inside(size_rect(), x, y)) {
            return SizeBox;
        }
        if (inside(style_rect(), x, y)) {
            return StyleBox;
        }
        if (inside(cancel_rect(), x, y)) {
            return CancelButton;
        }
        if (inside(save_rect(), x, y)) {
            return SaveButton;
        }
        if (y < rows_top()) {
            return NoTarget;
        }
        const size_t row = first_ + static_cast<size_t>((y - rows_top()) /
                                                        metrics_.row_height);
        // the strip under the last whole row shows no row
        return row < shown_.size() && row < first_ + visible_rows() &&
                               y < preview_rect().y - metrics_.row_gap
                       ? FirstRow + row
                       : NoTarget;
    }
    const bool in_footer = y >= footer_rect().y;
    for (const Field f : section_fields(section_)) {
        // a field that opens a page has only its button to press
        const Rect r = opens_list(f) ? button_rect(f) : field_rect(f);
        if (!in_footer && inside(r, x, y)) {
            return FontField + static_cast<size_t>(f);
        }
    }
    if (section_ == Section::Fonts && !in_footer &&
        inside(choose_rect(), x, y)) {
        return ChooseButton;
    }
    if (inside(cancel_rect(), x, y)) {
        return CancelButton;
    }
    return inside(save_rect(), x, y) ? SaveButton : NoTarget;
}

void SettingsForm::press(int x, int y)
{
    pressed_ = target_at(x, y);
}

bool SettingsForm::release(int x, int y)
{
    const size_t target = target_at(x, y);
    const size_t pressed = pressed_;
    pressed_ = NoTarget;
    if (target != NoTarget && target == pressed) {
        sidebar_focus_ = false; // the pointer chose something else
    }
    const bool changed =
            target != NoTarget && target == pressed && act(target, x, y);
    follow_focus();
    return changed;
}

void SettingsForm::put_cursor(TextField& field, const Rect& rect, int x)
{
    const int room = rect.width - 2 * metrics_.padding;
    const int start = rect.x + metrics_.padding + shift(field, room);
    field.set_cursor(field.offset_at(x - start, measure_));
}

bool SettingsForm::act(size_t target, int x, int y)
{
    switch (target) {
        case FontField:
        case SizeField:
        case StyleField:
        case TerminalField:
        case ScaleField:
        case AntialiasField:
        case HintingField:
        case RgbaField:
        case WallpaperField:
        case WallpaperModeField:
        case ClockFormatField:
        case DockField:
        case PrimaryMonitorField:
        case SecondaryMonitorField:
        case MonitorPlacementField:
        case LockDelayField:
        case DisplayOffField:
        case DisplayDpmsField:
        case ThemeField:
        case LightFromField:
        case LightToField:
        case PanelStyleField:
        case DockStyleField:
        case DockBarField:
        case DockClickField:
        case DockDesktopField:
        case LockStyleField:
        case LauncherStyleField:
        case SessionAutostartField:
        case SessionConfirmField:
        case KeyboardSwitchField:
        case KeyboardIndicatorField:
        case CursorThemeField:
        case CursorSizeField:
        case SystemTrayField:
        case ApplicationsMenuField:
        case LockBeforeSleepField:
        case XsettingsField:
        case GtkThemeField:
        case GtkThemeDarkField:
        case HotCornerField:
        case ClockPositionField:
        case WeekStartField:
        case NotificationsField:
        case FileManagerField:
        case WebBrowserField:
        case ImageViewerField: {
            focus_ = fields[target - FontField];
            if (is_choice(focus_)) {
                // the left half goes back, the right half goes on
                const Rect r = field_rect(focus_);
                step_choice(focus_, x < r.x + r.width / 2 ? -1 : 1);
                return true;
            }
            put_cursor(field_ref(focus_), field_rect(focus_), x);
            return true;
        }
        case SessionProgramsField:
        case PluginsField:
        case CommandsField:
        case KeyboardLayoutsField:
        case KeyboardShortcutsField:
            focus_ = fields[target - FontField];
            open_field_list();
            return true;
        case ChooseButton:
            open_picker();
            return true;
        case SectionAppearance:
        case SectionFonts:
        case SectionPanelDock:
        case SectionDisplays:
        case SectionPower:
        case SectionSecurity:
        case SectionApplications:
        case SectionSession:
        case SectionKeyboard:
        case SectionPlugins:
            set_section(static_cast<Section>(target - SectionAppearance));
            return true;
        case CancelButton:
            if (view_ == View::Picker) {
                close_picker();
            } else if (!shows_sidebar()) {
                close_list(false);
            } else {
                result_ = Result::Cancelled;
            }
            return true;
        case SaveButton:
            if (!shows_sidebar() && view_ != View::Picker) {
                close_list(true);
                return true;
            }
            return view_ == View::Picker ? choose() : request_save();
        case SearchBox:
            pane_ = Pane::Search;
            put_cursor(search_, search_rect(), x);
            return true;
        case SizeBox:
            pane_ = Pane::Size;
            put_cursor(pick_size_, size_rect(), x);
            return true;
        case StyleBox:
            pane_ = Pane::Style;
            return cycle_style(1);
        default:
            break;
    }
    // a row of the list
    if (shows_page()) {
        select(target - FirstRow);
        load_page_edit();
        if (!page_typed()) {
            page_step(1);
        }
        return true;
    }
    if (view_ == View::Plugins) {
        select(target - FirstRow);
        if (!plugins_[selected_].specs.empty() &&
            inside(plugin_button_rect(target - FirstRow), x, y)) {
            open_plugin_settings();
            return true;
        }
        switch_row();
        return true;
    }
    if (view_ != View::Picker) {
        select(target - FirstRow);
        switch_row();
        return true;
    }
    pane_ = Pane::Search;
    select(target - FirstRow);
    return true;
}

bool SettingsForm::request_save()
{
    for (const Field f : fields) {
        if (!problem(f).empty()) {
            // show the field that is wrong; the message tells why
            const Section was = section_;
            const Field before = focus_;
            section_ = section_of(f);
            focus_ = f;
            if (section_ != was) {
                show_section();
            }
            return section_ != was || focus_ != before;
        }
    }
    result_ = Result::Saved;
    status_.clear();
    return true;
}

bool SettingsForm::wheel(int notches, int x)
{
    if (shows_sidebar() && x >= 0 && x < metrics_.sidebar_width) {
        const int target =
                std::clamp(sidebar_scroll_ + notches * metrics_.row_height, 0,
                           max_sidebar_scroll());
        const bool moved = target != sidebar_scroll_;
        sidebar_scroll_ = target;
        return moved;
    }
    if (view_ == View::Form) {
        const int target = std::clamp(scroll_ + notches * metrics_.row_height,
                                      0, max_scroll());
        const bool moved = target != scroll_;
        scroll_ = target;
        return moved;
    }
    const auto step = static_cast<long>(notches) * metrics_.scroll_step;
    const auto target = std::clamp(static_cast<long>(first_) + step, 0L,
                                   static_cast<long>(max_first()));
    const bool changed = static_cast<size_t>(target) != first_;
    first_ = static_cast<size_t>(target);
    return changed;
}

//! The keys that edit a field; true when the field or the cursor changed
bool SettingsForm::edit(TextField& field, Key pressed)
{
    bool changed = false;
    switch (pressed) {
        case Key::Left:
            changed = field.left();
            break;
        case Key::Right:
            changed = field.right();
            break;
        case Key::Home:
            changed = field.home();
            break;
        case Key::End:
            changed = field.end();
            break;
        case Key::Back:
            changed = field.backspace();
            break;
        case Key::Delete:
            changed = field.erase();
            break;
        default:
            return false;
    }
    if (changed && (pressed == Key::Back || pressed == Key::Delete)) {
        status_.clear();
    }
    return changed;
}

//! What a choice is when nothing is set: "" is the first of most of them, a
//! switch has the value of the shell
std::string SettingsForm::default_choice(Field field)
{
    switch (field) {
        case Field::DisplayDpms:
        case Field::SessionAutostart:
        case Field::SystemTray:
        case Field::ApplicationsMenu:
        case Field::LockBeforeSleep:
        case Field::Xsettings:
            return "yes";
        case Field::GtkTheme:
            return "Adwaita";
        case Field::GtkThemeDark:
            return "Adwaita-dark";
        case Field::SessionConfirm:
        case Field::KeyboardIndicator:
        case Field::DockDesktop:
            return "no";
        default:
            break;
    }
    return "";
}

//! The next (or the previous) value of a choice; the first one is the default
void SettingsForm::step_choice(Field field, int direction)
{
    const auto options = options_of(field);
    const auto n = static_cast<long>(options.size());
    const auto found = std::find_if(
            options.begin(), options.end(),
            [&](const auto& option) { return text(field) == option.first; });
    const long at = found == options.end() ? 0 : found - options.begin();
    field_ref(field).set_text(
            options[static_cast<size_t>((at + direction + n) % n)].first);
    status_.clear();
}

bool SettingsForm::key(Key pressed)
{
    const bool changed = key_in_view(pressed);
    follow_focus(); // a closed list or a new focus may be out of the window
    return changed;
}

bool SettingsForm::key_in_view(Key pressed)
{
    if (sidebar_focus_ && shows_sidebar()) {
        return sidebar_key(pressed);
    }
    sidebar_focus_ = false;
    switch (view_) {
        case View::Picker:
            return picker_key(pressed);
        case View::Plugins:
            return plugins_key(pressed);
        case View::PluginSettings:
        case View::Commands:
            return page_key(pressed);
        case View::Programs:
        case View::Layouts:
        case View::Shortcuts:
            return list_view_key(pressed);
        case View::Form:
            break;
    }
    return form_key(pressed);
}

bool SettingsForm::form_key(Key pressed)
{
    // the fields of the section that shows are the ones to go through
    const std::vector<Field>& list = section_fields(section_);
    const auto place = static_cast<size_t>(
            std::find(list.begin(), list.end(), focus_) - list.begin());
    const auto at = [&](size_t index) { return list[index % list.size()]; };
    switch (pressed) {
        case Key::Tab:
        case Key::Down:
            // like a combo box: the list of fonts opens from the font field
            if (pressed == Key::Down && focus_ == Field::Font) {
                open_picker();
                return true;
            }
            if (place + 1 >= list.size()) { // the way round goes by the panel
                sidebar_focus_ = true;
                return true;
            }
            focus_ = at(place + 1);
            return true;
        case Key::BackTab:
        case Key::Up:
            if (place == 0) {
                sidebar_focus_ = true;
                return true;
            }
            focus_ = at(place - 1);
            return true;
        case Key::NextSection:
        case Key::PrevSection:
            step_section(pressed);
            return true;
        case Key::Return:
            if (opens_list(focus_)) {
                open_field_list();
                return true;
            }
            return request_save();
        case Key::Escape:
            result_ = Result::Cancelled;
            return true;
        case Key::PageUp:
        case Key::PageDown:
            return false;
        case Key::Left:
        case Key::Right:
        case Key::Home:
        case Key::End:
        case Key::Back:
        case Key::Delete:
            break;
    }
    if (opens_list(focus_)) {
        return false; // there is no text to edit
    }
    if (is_choice(focus_)) {
        switch (pressed) {
            case Key::Left:
            case Key::Right:
                step_choice(focus_, pressed == Key::Left ? -1 : 1);
                return true;
            case Key::Back:
            case Key::Delete: { // back to the default
                const std::string value = default_choice(focus_);
                const bool changed = text(focus_) != value;
                field_ref(focus_).set_text(value);
                status_.clear();
                return changed;
            }
            default:
                return false;
        }
    }
    return edit(field_ref(focus_), pressed);
}

//! The keys that move in the list of fonts
bool SettingsForm::list_key(Key pressed)
{
    const size_t page = visible_rows();
    switch (pressed) {
        case Key::Up:
            return select(selected_ > 0 ? selected_ - 1 : 0);
        case Key::Down:
            return select(selected_ + 1);
        case Key::PageUp:
            return select(selected_ > page ? selected_ - page : 0);
        case Key::PageDown:
            return select(selected_ + page);
        case Key::Home:
            return select(0);
        case Key::End:
            return select(list_size());
        default:
            return false;
    }
}

bool SettingsForm::size_step(int direction)
{
    const double size = preview_size() + direction;
    const double limited =
            std::clamp(size, wm::min_font_size, wm::max_font_size);
    const std::string text = size_text(limited);
    const bool changed = text != pick_size_.text();
    pick_size_.set_text(text);
    return changed;
}

bool SettingsForm::cycle_style(int direction)
{
    // the default style is the first of the choices, then the styles
    std::vector<std::string> choices = {""};
    choices.insert(choices.end(), pick_styles_.begin(), pick_styles_.end());
    const auto found = std::find(choices.begin(), choices.end(), pick_style_);
    const auto n = static_cast<long>(choices.size());
    const long at = found - choices.begin();
    const auto to = static_cast<size_t>((at + direction % n + n) % n);
    const bool changed = choices[to] != pick_style_;
    pick_style_ = choices[to];
    return changed;
}

bool SettingsForm::picker_key(Key pressed)
{
    switch (pressed) {
        case Key::Return:
            choose();
            return true;
        case Key::Escape:
            if (!search_.text().empty()) {
                search_.set_text(""); // the first Escape clears the search
                search("");
            } else {
                close_picker();
            }
            return true;
        case Key::Tab:
        case Key::BackTab: {
            const int step = pressed == Key::Tab ? 1 : 2;
            pane_ = static_cast<Pane>((static_cast<int>(pane_) + step) % 3);
            return true;
        }
        default:
            break;
    }
    switch (pane_) {
        case Pane::Search: {
            if (list_key(pressed)) {
                return true;
            }
            const std::string before = search_.text();
            const bool changed = edit(search_, pressed);
            if (before != search_.text()) {
                search(search_.text());
            }
            return changed;
        }
        case Pane::Size:
            if (pressed == Key::Up || pressed == Key::Down) {
                return size_step(pressed == Key::Up ? 1 : -1);
            }
            if (pressed == Key::PageUp || pressed == Key::PageDown) {
                return list_key(pressed);
            }
            return edit(pick_size_, pressed);
        case Pane::Style:
            switch (pressed) {
                case Key::Up:
                case Key::Left:
                    return cycle_style(-1);
                case Key::Down:
                case Key::Right:
                    return cycle_style(1);
                default:
                    return list_key(pressed);
            }
    }
    return false;
}

bool SettingsForm::type(const std::string& typed)
{
    std::string text = printable(typed);
    if (text.empty() || sidebar_focus_) {
        return false;
    }
    if (view_ == View::Programs) {
        return text == " " && switch_program();
    }
    if (view_ == View::Plugins) {
        return text == " " && switch_plugin();
    }
    if (shows_page()) {
        if (!page_typed()) {
            return text == " " && page_step(1);
        }
        return page_edited(page_edit_.insert(text));
    }
    if (view_ == View::Layouts) {
        if (text == " ") { // the names are found by their first words
            return switch_layout();
        }
        find_ += text;
        if (!find_layout()) {
            find_.resize(find_.size() - text.size()); // nothing begins so
        }
        return true;
    }
    if (view_ == View::Shortcuts) {
        return false;
    }
    if (view_ == View::Form) {
        if (opens_list(focus_)) {
            if (text != " ") {
                return false;
            }
            open_field_list();
            return true;
        }
        status_.clear();
        if (is_choice(focus_)) { // Space goes to the next value
            if (text != " ") {
                return false;
            }
            step_choice(focus_, 1);
            return true;
        }
        return field_ref(focus_).insert(text);
    }
    switch (pane_) {
        case Pane::Search:
            search_.insert(text);
            search(search_.text());
            return true;
        case Pane::Size:
            // a number: the other characters are not wanted
            text.erase(std::remove_if(
                               text.begin(), text.end(),
                               [](char c) {
                                   return std::isdigit(
                                                  static_cast<unsigned char>(
                                                          c)) == 0 &&
                                          c != '.';
                               }),
                       text.end());
            return pick_size_.insert(text);
        case Pane::Style:
            break;
    }
    return false;
}

} // namespace tiny::app
