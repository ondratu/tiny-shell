#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "plugin/plugin_info.h"
#include "text_field.h"
#include "widget.h"
#include "wm/config.h"
#include "wm/keyboard.h"

namespace tiny::app {

/**
 * @short The state and the behaviour of tiny-settings, without any drawing.
 *
 * The owner (`src/settings.cc`) passes in the size of the window and the
 * input, asks what is shown and where, and draws it. `set_measure()` tells how
 * wide a text is (for the pointer), `set_plugins_supported()` whether the
 * build can run plugins.
 *
 * The form writes no file: when `result()` is Saved, the owner reads
 * `clean_values()`, `programs()` and `plugins()` and writes.
 *
 * All the numbers are pixels, except the size of the font, which is in points.
 * A click is a press and a release on the same thing, so a press that moves
 * away before the release does nothing.
 *
 * What the user sees is described in doc/applications.md, the rules behind it
 * in doc/developers/ui-guidelines.md.
 */
class SettingsForm {
  public:
    enum class View {
        Form,
        Picker,
        Programs,
        Layouts,
        Shortcuts,
        Plugins,
        PluginSettings,
        Commands
    };

    //! The groups of the settings, in the panel at the left
    enum class Section {
        Appearance,
        Fonts,
        PanelDock,
        Displays,
        Keyboard,
        Power,
        Applications,
        Session,
        Security,
        Plugins
    };

    enum class Field {
        Font,
        Size,
        Style,
        Terminal,
        Scale,
        Antialias, //!< a choice, see `xft_option()`
        Hinting,
        Rgba,
        Wallpaper, //!< the path of a PNG or JPEG, typed (there is no browser)
        WallpaperMode,    //!< a choice: fill, center or tile
        ClockFormat,      //!< a `strftime()` format; empty is no clock
        Dock,             //!< a choice: auto-hide, on or off
        PrimaryMonitor,   //!< auto (empty), a number or the name of an output
        SecondaryMonitor, //!< the same
        MonitorPlacement, //!< a choice: keep, right, left, above or below
        LockDelay,   //!< a choice: the minutes from the display off to the lock
        DisplayOff,  //!< a choice: the minutes to switch the display off
        DisplayDpms, //!< a choice: yes or no, DPMS switches the display off
        Theme,       //!< a choice: the style of the theme, dark, light or auto
        LightFrom,   //!< a choice: the time of day that the light style begins
        LightTo,     //!< a choice: the time of day that the dark style begins
        PanelStyle,  //!< a choice: the panel follows the theme, light or dark
        DockStyle,   //!< a choice: the same for the dock
        DockBar,     //!< a choice: the bar of the dock is full or half height
        DockClick,   //!< a choice: a click on the focused window hides it
        DockDesktop, //!< a choice: yes or no, an icon in the dock hides all
        LockStyle,   //!< a choice: the same for the lock screen
        LauncherStyle,    //!< a choice: the same for the launcher
        SessionAutostart, //!< a choice: yes or no, the autostart programs start
        SessionConfirm, //!< a choice: yes or no, a dialog asks before the logout
        SessionPrograms,   //!< opens the list of the programs of the autostart
        KeyboardLayouts,   //!< opens the list of the layouts of the keyboard
        KeyboardSwitch,    //!< a choice: the keys that switch the layout
        KeyboardShortcuts, //!< opens the list of the keys of the shell
        KeyboardIndicator, //!< a choice: yes or no, the layout is in the panel
        Plugins,           //!< opens the list of the plugins
        CursorTheme,       //!< a choice: an installed theme of the pointer
        CursorSize,        //!< a choice: the size of the pointer in pixels
        SystemTray,        //!< a choice: yes or no, the icons of programs show
        ApplicationsMenu,  //!< a choice: yes or no, the menu in the panel
        LockBeforeSleep,   //!< a choice: yes or no, a closed lid locks
        Xsettings,         //!< a choice: yes or no, GTK and Qt get the theme
        GtkTheme,          //!< a choice: an installed GTK theme, light look
        GtkThemeDark,      //!< a choice: an installed GTK theme, dark look
        HotCorner, //!< a choice: what the top left corner of the screen does
        ClockPosition, //!< a choice: the clock is in the center, left or right
        WeekStart,     //!< a choice: the calendar starts with Monday or Sunday
        Notifications, //!< a choice: the count of notifications is in the panel
                       //!< auto, always or never
        Commands,      //!< opens the page of the commands of the main menu
        FileManager,   //!< a choice: the program that opens folders
        WebBrowser,    //!< a choice: the program that opens web pages
        ImageViewer    //!< a choice: the program that opens pictures
    };

    //! What has the keyboard in the list of fonts
    enum class Pane { Search, Size, Style };

    enum class Key {
        Up,
        Down,
        Left,
        Right,
        PageUp,
        PageDown,
        Home,
        End,
        Return,
        Back, //!< backspace
        Delete,
        Escape,
        Tab,
        BackTab,     //!< Shift+Tab
        NextSection, //!< Ctrl+Page Down
        PrevSection  //!< Ctrl+Page Up
    };

    /**
     * The key of the form that a key of the keyboard (an X keysym) is, if
     * any; with the shift, Tab goes back. The text is not a key: it is typed.
     */
    static std::optional<Key> key_for(unsigned long keysym, bool shift);

    /**
     * The key that a key of the keyboard with the control is: Page Down and
     * Tab are the next section, Page Up and Shift+Tab the previous one (the
     * shift turns any of them back).
     */
    static std::optional<Key> section_key_for(unsigned long keysym, bool shift);

    //! Editing goes on until the user saves (Saved) or gives up (Cancelled)
    enum class Result { Editing, Saved, Cancelled };

    //! The texts of the fields, as the user sees them
    struct Values {
        std::string font;
        std::string terminal;
        std::string scale;
        std::string size = "12"; //!< in points at the scale 1
        std::string style;       //!< "" is the default style of the family
        //! The values of `[xft]` ("" is not set)
        std::string antialias;
        std::string hinting;
        std::string rgba;
        //! The path of the wallpaper ("" is none) and how it covers the screen
        // NOLINTBEGIN(readability-redundant-member-init) ; the initializer
        // keeps -Wmissing-field-initializers quiet where a form is made
        std::string wallpaper{};
        std::string wallpaper_mode{};
        //! The format of the clock of the panel ("" is no clock) and the mode
        //! of the dock ("" is auto-hide, then "on" and "off")
        std::string clock_format{};
        std::string dock{};
        //! The monitors of `[monitors]`: "" is auto and keep
        std::string primary_monitor{};
        std::string secondary_monitor{};
        std::string monitor_placement{};
        //! The minutes from the display off to the lock ("" is never, then
        //! 0, 1, 2, 5, 10 and 30)
        std::string lock_delay{};
        //! The minutes without input to switch the display off ("" leaves
        //! the X server as it is, then "never", 5, 10, 15, 30 and 60)
        std::string display_off{};
        std::string display_dpms = "yes"; //!< the default
        //! The style of the theme ("" is dark, then "light" and "auto"), the
        //! times of the day that "auto" is light from and to ("07:00") and
        //! the looks of the panel and the dock ("" follows the theme, then
        //! "light" and "dark")
        std::string theme{};
        std::string light_from = "07:00";
        std::string light_to = "19:00";
        std::string panel_style{};
        std::string dock_style{};
        //! The height of the bar of the dock ("" is full, then "half")
        std::string dock_bar{};
        //! A click on the icon of the focused window ("" hides the window,
        //! then "focus")
        std::string dock_click{};
        std::string dock_desktop = "no"; //!< the icon that shows the desktop
        std::string lock_style{};        //!< like the panel: "", light, dark
        std::string launcher_style{};    //!< the same
        //! `[session]`: autostart and the question before the logout (yes, no)
        std::string session_autostart = "yes";
        std::string session_confirm = "no";
        //! The option `grp:...` that switches the layouts ("" is none)
        std::string keyboard_switch{};
        //! The layout in use is shown in the panel (yes, no)
        std::string keyboard_indicator = "no";
        //! The theme of the pointer and its size ("" is the one of the
        //! system)
        std::string cursor_theme{};
        std::string cursor_size{};
        //! `[panel] system_tray` and `applications_menu`, `[lock]
        //! before_sleep` and `[theme] xsettings` (yes, no)
        std::string system_tray = "yes";
        std::string applications_menu = "yes";
        std::string lock_before_sleep = "yes";
        std::string xsettings = "yes";
        //! `[theme] gtk_theme` and `gtk_theme_dark`: the themes of GTK 3 that
        //! the programs are told; never empty
        std::string gtk_theme = "Adwaita";
        std::string gtk_theme_dark = "Adwaita-dark";
        //! `[desktop] hot_corner`: "" is nothing, then "show-desktop"
        std::string hot_corner{};
        //! `[panel] clock_position`: "" is the center, then left and right
        std::string clock_position{};
        //! `[panel] week_start`: "" is Monday, then sunday
        std::string week_start{};
        //! `[panel] notifications`: "" is auto, then always and never
        std::string notifications{};
        //! `[commands]`: "" is automatic (the key is not written); the items
        //! of Suspend and Hibernate are "" or "off" (see `command_page()`)
        std::string lock_command{};
        std::string reboot_command{};
        std::string poweroff_command{};
        std::string suspend_item{};
        std::string suspend_command{};
        std::string hibernate_item{};
        std::string hibernate_command{};
        //! The default applications: the id of a desktop file ("" is none),
        //! kept by `mimeapps.list` and not by the file of the shell
        std::string file_manager{};
        std::string web_browser{};
        std::string image_viewer{};
        // NOLINTEND(readability-redundant-member-init)
    };

    //! The sizes of the parts, at the scale 1
    struct Metrics {
        int margin = 16;
        int sidebar_width = 150; //!< the panel with the sections
        int padding = 8;         //!< inside of a field, left and right
        int label_width = 90;    //!< the labels left of the fields
        int row_height = 34;     //!< a field, a button, a row of the list
        int row_gap = 14;        //!< between the fields
        int note_height = 52;    //!< the three small lines under a field
        int button_width = 100;  //!< Save and Cancel
        int choose_width = 120;  //!< the button that opens the list of fonts
        int text_size = 15;      //!< the font of the text, in pixels
        int scroll_step = 3;     //!< the rows of one notch of the wheel
        int preview_rows = 3;    //!< the height of the preview, in rows

        //! Every size multiplied by the factor and rounded
        static Metrics scaled(double factor);
    };

    //! The size of the window and the least size it can have
    struct WindowSize {
        int width;
        int height;
        int min_width;
        int min_height;
    };

    /**
     * The size of the window at the start, at the scale: as high as the form
     * (`form_height`), but no more than the screen has room for, and never
     * less than `min_height` (the form scrolls in the rest).
     */
    static WindowSize start_size(double scale, int form_height, int min_height,
                                 int screen_width, int screen_height);

    //! A program of the autostart, as the list of them shows it
    struct Program {
        std::string id; //!< the name of its file
        std::string name;
        bool system = false; //!< the system has it, otherwise it is the user's
        bool enabled = true; //!< it starts
        //! Why it does not start for a cause the list can't change; empty
        //! when the list can switch it
        std::string reason;
    };

    //! A layout or a variant in the list of the layouts
    struct Layout {
        wm::KeyboardLayout layout;
        size_t order = 0; //!< 1 for the first chosen one, 0 when not chosen
    };

    //! A plugin, as the list of the plugins shows it
    struct PluginRow {
        std::string id;
        std::string name;
        std::string description;
        std::string version;
        std::string origin;   //!< "System", "User", "User, replaces 1.0"
        bool user = false;    //!< it is in the directory of the user: can go
        bool enabled = false; //!< it runs
        bool remove = false;  //!< it is deleted when the settings are saved
        //! Why it can't be switched on (a wrong plugin.ini); empty when it can
        std::string reason;
        std::vector<plugin::SettingSpec> specs; //!< its settings
        std::vector<std::string> values;        //!< the value of each one
    };

    //! The names of the styles of a family
    using StylesFn =
            std::function<std::vector<std::string>(const std::string&)>;

    SettingsForm(const Values& initial, std::vector<std::string> families,
                 const Metrics& metrics, StylesFn styles_of = nullptr);

    /// How wide a text is, so that a click can find a place in it.
    void set_measure(TextField::Measure measure)
    {
        measure_ = std::move(measure);
    }

    /// The monitors that the fields Primary and Secondary offer, besides
    /// Auto: "1: HDMI-1 1920x1080". The value of a choice is the name of the
    /// output (the number when it has none). Call it before the form is used.
    void set_monitors(const wm::Monitors& monitors);

    /// An application that a default-application field offers: the id of its
    /// desktop file and the name that the user sees.
    using AppOption = std::pair<std::string, std::string>;

    /// The applications that can be the default one of a field (FileManager,
    /// WebBrowser or ImageViewer), in the order they are offered. The value
    /// that the form started with stays choosable when it is not among them.
    /// Call it before the form is used.
    void set_applications(Field field, std::vector<AppOption> options);

    //! The names of the cursor themes that can be chosen (the one in the
    //! form is offered too, when it is not there)
    void set_cursor_themes(std::vector<std::string> names);

    //! The names of the GTK themes that are installed (the choices of
    //! `GtkTheme` and `GtkThemeDark`)
    void set_gtk_themes(std::vector<std::string> names);

    /// The value that the form uses for the monitor a setting names ("auto",
    /// a number or an output): "" is auto, else the name or the number.
    static std::string monitor_value(const wm::Monitors& monitors,
                                     const std::string& spec);

    /// The programs of the autostart that the list shows. Call it before the
    /// form is used.
    void set_programs(std::vector<Program> programs)
    {
        programs_ = std::move(programs);
    }

    /// The programs as the user switched them.
    const std::vector<Program>& programs() const { return programs_; }

    /// How many start, the summary of the field: "3 on, 1 off".
    std::string programs_summary() const;

    /// The plugins that the list shows. Call it before the form is used.
    void set_plugins(std::vector<PluginRow> plugins)
    {
        plugins_ = std::move(plugins);
    }

    /// The plugins as the user switched them.
    const std::vector<PluginRow>& plugins() const { return plugins_; }

    /// Whether plugins can run (they can, unless the build has no Lua). Call
    /// it before the form is used.
    void set_plugins_supported(bool supported)
    {
        plugins_supported_ = supported;
    }

    /// Whether the view has the panel of the sections at its left, and Cancel
    /// and Save of the whole form under it: the form, and the list of the
    /// plugins when it is the section itself.
    bool shows_sidebar() const
    {
        return view_ == View::Form ||
               (view_ == View::Plugins && plugins_supported_);
    }

    /// The page of settings that shows (the settings of a plugin, or the
    /// commands of the main menu), and what is wrong with them (empty when all
    /// the values can be saved).
    const PluginRow& page() const
    {
        return view_ == View::Commands ? commands_ : plugins_[plugin_row_];
    }
    std::string page_problem() const;

    /// The text that is typed for the setting that is selected (a text or a
    /// number); the cursor is in it.
    const TextField& page_edit() const { return page_edit_; }

    /// Whether the setting that is selected is typed, not chosen.
    bool page_typed() const;

    /// What is written in an empty row of the commands ("Automatic"); empty
    /// for the other rows and pages.
    std::string placeholder(size_t row) const;

    /// What the commands are, the summary of the field: "Automatic" or
    /// "2 set".
    std::string commands_summary() const;

    /// The commands of the files of the system, without the one of the user
    /// (see `set_system_commands()` of the page). Call it before the form is
    /// used.
    void set_system_commands(const Values& system);

    /// Whether the value of a row of the page can be saved. The commands are
    /// taken as the files have them.
    bool page_value_valid(size_t row) const;

    /// The layouts that the list shows and the ones that are chosen (in the
    /// order of switching); a chosen one that the system does not list is added
    /// to the list. Call it before the form is used.
    void set_layouts(std::vector<wm::KeyboardLayout> known,
                     const std::vector<wm::KeyboardLayout>& chosen);

    /// The chosen layouts, in the order of switching.
    std::vector<wm::KeyboardLayout> layouts() const;

    /// The button at the end of the row of a plugin that opens its settings,
    /// for `first()` + n (a plugin without settings has none).
    Rect plugin_button_rect(size_t index) const;

    /// The width of the origin at the right of a row of a plugin, when the
    /// name and the origin share `room` pixels: the name comes first, but the
    /// origin keeps a third of the room (or all it needs, when that is less).
    static int plugin_origin_width(int room, int name, int origin);

    /// What is wrong under the list of the plugins: why the last change or
    /// save failed, else why the selected plugin is broken, else the wrong
    /// field of another section (in a build without plugins: that they do
    /// not run). Empty when there is nothing to say.
    std::string plugins_problem() const;

    /// The rows of the list of the layouts, and of the list of the shortcuts.
    const std::vector<Layout>& layout_rows() const { return layouts_; }
    const std::vector<wm::KeyboardShortcut>& shortcut_rows() const
    {
        return shortcuts_;
    }

    /// The chosen layouts, the summary of the field: "cz, us" or
    /// "System default" when none is chosen.
    std::string layouts_summary() const;

    /// How many shortcuts there are, the summary of the field: "11 shortcuts".
    std::string shortcuts_summary() const;

    /// What was typed to find a name in the list of the layouts.
    const std::string& layouts_find() const { return find_; }

    /// The size of the window.
    void resize(int width, int height);

    /// The height that shows the form without scrolling.
    int form_height() const;

    /// The least height of the window: the sections and one row with the
    /// buttons; what is higher than the window scrolls.
    int min_height() const;

    View view() const { return view_; }

    Result result() const { return result_; }

    Field focus() const { return focus_; }

    // The sections

    static constexpr size_t section_count = 10;

    /// The section that shows.
    Section section() const { return section_; }

    /// Show a section; the focus goes to its first field.
    void set_section(Section section);

    /// The name of a section, as the panel shows it.
    static const char* section_title(Section section);

    //! The name of the symbolic icon that stands before the title of a
    //! section (see data/tiny-shell/icons)
    static const char* section_icon(Section section);

    /// The fields of a section, from the top.
    static const std::vector<Field>& section_fields(Section section);

    /// The section a field is in.
    static Section section_of(Field field);

    /// The panel with the sections, and the item of one of them (the panel
    /// scrolls when the window is lower than the sections).
    Rect sidebar_rect() const;
    Rect section_rect(Section section) const;

    /// Whether the keyboard is on the panel with the sections: Up and Down
    /// change the section, Tab, Right and Return go to the fields.
    bool sidebar_focused() const { return sidebar_focus_; }

    /// How far the panel is scrolled, and the most it can be.
    int sidebar_scroll() const { return sidebar_scroll_; }
    int max_sidebar_scroll() const;

    /// The thumb of the scroll bar of the panel at its right edge (zero size
    /// when the panel is not scrolled).
    Rect sidebar_thumb() const;

    /// A short help for a field; empty when it has none.
    static const char* hint(Field field);

    /// What a field does, in small lines under it (three at most); empty when it has no
    /// note. A section where a field has one has taller rows.
    static const char* note(Field field);
    static bool section_has_notes(Section section);

    /// The texts of the fields.
    Values values() const;

    /// The field, with the text and the cursor.
    const TextField& field(Field field) const;

    /// Whether the field is a choice of a few values (it has no cursor).
    static bool is_choice(Field field);

    /// The option of `[xft]` that a choice sets; the field must be Antialias,
    /// Hinting or Rgba.
    static wm::XftOption xft_option(Field field);

    /// The name of the value of a choice, as the user sees it.
    std::string choice_label(Field field) const;

    /// The text of a field.
    const std::string& text(Field field) const
    {
        return this->field(field).text();
    }

    /// What is wrong in a field, empty when the text can be saved.
    std::string problem(Field field) const;

    /// What is wrong in the first field that has a problem; empty when none.
    std::string problem() const;

    /// The values to write: the texts of the fields without the blanks at both
    /// ends.
    Values clean_values() const;

    /// The message under the fields (a failed write); cleared by an edit.
    const std::string& status() const { return status_; }

    /// The write failed: editing goes on and `message` is shown.
    void reject(const std::string& message);

    /// How far to the left the text of a field is moved so that its cursor
    /// shows, in a field with `room` pixels for the text (zero or less).
    int shift(const TextField& field, int room) const;

    // The form

    /// Whether the field is a summary with a button that opens a page, not a
    /// value (see `summary()` and `button_label()`).
    static bool opens_list(Field field);

    /// What the page of such a field holds: "3 on, 1 off", "cz, us"...; empty
    /// for the other fields.
    std::string summary(Field field) const;

    /// The text of the button of such a field; empty for the other fields.
    static const char* button_label(Field field);

    Rect label_rect(Field field) const;
    //! The text field or the choice; of a field that opens a page the place of
    //! its summary
    Rect field_rect(Field field) const;
    //! The button after the field: of a field that opens a page, and of the
    //! font (see `choose_rect()`)
    Rect button_rect(Field field) const;
    //! The place of the note under a field (see `note()`)
    Rect note_rect(Field field) const;
    Rect choose_rect() const;
    //! Cancel; in the list of fonts it goes back
    Rect cancel_rect() const;
    //! Save; in the list of fonts it is Select
    Rect save_rect() const;

    /// Where the small picture of the wallpaper is drawn: between the first and
    /// the second field of the Appearance (above the path of the file).
    Rect thumbnail_rect() const;

    /// Where the problem, and under it the hint, are written.
    Rect message_rect() const;

    /// The strip over the message and the buttons: the fields that are taller
    /// than the window scroll under it, so it is painted over them.
    Rect footer_rect() const;

    /// The thumb of the scroll bar of the form at the right edge (zero size
    /// when everything is visible).
    Rect form_thumb() const;

    // The list of fonts

    Pane pane() const { return pane_; }

    const TextField& search_field() const { return search_; }

    const std::string& query() const { return search_.text(); }

    /// The families that match the search.
    const std::vector<std::string>& families() const { return shown_; }

    /// The index in `families()` of the selected one.
    size_t selected() const { return selected_; }

    /// The first row that shows.
    size_t first() const { return first_; }

    /// How many rows fit under the search field (at least one).
    size_t visible_rows() const;

    Rect search_rect() const;

    /// The row of the list in the coordinates of the window, for `first()` + n.
    Rect row_rect(size_t index) const;

    const TextField& size_field() const { return pick_size_; }

    /// The style that is chosen, "" is the default one.
    const std::string& pick_style() const { return pick_style_; }

    /// The styles of the selected family.
    const std::vector<std::string>& pick_styles() const { return pick_styles_; }

    /// What is wrong with the size in the list, empty when it is right.
    std::string pick_problem() const;

    Rect size_label_rect() const;
    Rect size_rect() const;
    Rect style_label_rect() const;
    Rect style_rect() const;

    /// Where the preview is drawn.
    Rect preview_rect() const;

    /// The selected family, empty when there is none.
    const std::string& preview_family() const;

    /// The size of the preview in points (at the scale 1); the size of the
    /// form when the one in the list is wrong.
    double preview_size() const;

    /// The text of the preview.
    static const char* preview_text();

    /// A button went down at the point.
    void press(int x, int y);

    /// The button went up; acts when it is on the thing that was pressed.
    /// True when something changed.
    bool release(int x, int y);

    /// The wheel by notches, positive goes down; true when something changed.
    /// Over the panel with the sections (`x`) it scrolls the panel.
    bool wheel(int notches, int x = -1);

    /// A key; true when something changed.
    bool key(Key pressed);

    /// A text that was typed (in UTF-8): it goes to the focused field or to
    /// the search; true when something changed.
    bool type(const std::string& typed);

    /// Show the list of fonts at the font, the size and the style of the form.
    void open_picker();

    /// Take the selected family, size and style into the form and show it.
    /// False (and the list stays) when the size is wrong.
    bool choose();

    /// Show the form again, the font is as it was.
    void close_picker();

    // The list of the programs of the autostart: a row for each, with the
    // same scrolling as the list of fonts

    /// Show the list of the programs.
    void open_programs();

    /// Show the form again: the switches stay (`keep`) or go back to what they
    /// were when the list was opened.
    void close_programs(bool keep);

    /// The list of the plugins: the section, or the page of a build without
    /// plugins, where the switches stay (`keep`) or go back to what they were
    /// when it was opened.
    void open_plugins();
    void close_plugins(bool keep);

    /// The page of the commands of the main menu; what was typed stays
    /// (`keep`) or goes back to what it was when the page was opened.
    void open_commands();
    void close_commands(bool keep);

    /// The list of the layouts (see `set_layouts`) and the list of the
    /// shortcuts, with the same scrolling.
    void open_layouts();
    void close_layouts(bool keep);
    void open_shortcuts();
    void close_shortcuts();

  private:
    enum Target : size_t {
        NoTarget,
        FontField,
        SizeField,
        StyleField,
        TerminalField,
        ScaleField,
        AntialiasField,
        HintingField,
        RgbaField,
        WallpaperField,
        WallpaperModeField,
        ClockFormatField,
        DockField,
        PrimaryMonitorField,
        SecondaryMonitorField,
        MonitorPlacementField,
        LockDelayField,
        DisplayOffField,
        DisplayDpmsField,
        ThemeField,
        LightFromField,
        LightToField,
        PanelStyleField,
        DockStyleField,
        DockBarField,
        DockClickField,
        DockDesktopField,
        LockStyleField,
        LauncherStyleField,
        SessionAutostartField,
        SessionConfirmField,
        SessionProgramsField, //!< the fields are in the order of `Field`
        KeyboardLayoutsField,
        KeyboardSwitchField,
        KeyboardShortcutsField,
        KeyboardIndicatorField,
        PluginsField,
        CursorThemeField,
        CursorSizeField,
        SystemTrayField,
        ApplicationsMenuField,
        LockBeforeSleepField,
        XsettingsField,
        GtkThemeField,
        GtkThemeDarkField,
        HotCornerField,
        ClockPositionField,
        WeekStartField,
        NotificationsField,
        CommandsField,
        FileManagerField,
        WebBrowserField,
        ImageViewerField,
        ChooseButton,
        CancelButton,
        SaveButton,
        SearchBox,
        SizeBox,
        StyleBox,
        SectionAppearance, //!< the items of the panel, in the order of `Section`
        SectionFonts,
        SectionPanelDock,
        SectionDisplays,
        SectionPower,
        SectionSecurity,
        SectionApplications,
        SectionSession,
        SectionKeyboard,
        SectionPlugins,
        FirstRow //!< and the rows of the list from here
    };

    //! The values of a choice
    static wm::XftChoices choices_of(Field field);

    //! The values of a choice and the names a form shows for them; the
    //! monitors are the ones of `set_monitors()`
    std::vector<std::pair<std::string, std::string>>
    options_of(Field field) const;
    TextField& field_ref(Field field);
    PluginRow& page_ref()
    {
        return view_ == View::Commands ? commands_ : plugins_[plugin_row_];
    }
    //! Whether the view is a page of settings
    bool shows_page() const
    {
        return view_ == View::PluginSettings || view_ == View::Commands;
    }
    size_t target_at(int x, int y) const;
    bool act(size_t target, int x, int y);
    bool request_save();
    bool edit(TextField& field, Key pressed);
    void step_choice(Field field, int direction);
    static std::string default_choice(Field field);
    bool form_key(Key pressed);
    bool picker_key(Key pressed);
    bool list_key(Key pressed);
    bool list_view_key(Key pressed);
    bool switch_program();
    bool switch_plugin();
    bool remove_plugin();
    bool plugins_key(Key pressed);
    void show_section(); //!< the view of the section that was chosen
    void step_section(Key pressed);
    bool sidebar_key(Key pressed); //!< a key while the panel has the keyboard
    void follow_section();         //!< scroll the panel to the section
    bool page_key(Key pressed);
    bool page_step(int direction);
    bool page_edited(bool changed);
    void open_plugin_settings();
    void load_page_edit();
    bool switch_layout();
    bool switch_row();  //!< the row that is selected in the list that shows
    bool find_layout(); //!< select the first name that begins with `find_`
    void close_list(bool keep);
    void open_field_list();
    size_t list_size() const; //!< the rows of the list that shows
    bool size_step(int direction);
    bool cycle_style(int direction);
    bool select(size_t index);
    void search(const std::string& query);
    void refresh_styles();
    void put_cursor(TextField& field, const Rect& rect, int x);
    void reveal();
    size_t max_first() const;
    int rows_top() const;
    int row_pitch(Section section) const;
    //! The height of the rows of the section that shows
    int content_height() const;
    int max_scroll() const;
    //! The top of a row of the form when it is not scrolled
    int row_top(Field field) const;
    //! Scroll the form so that the focused field is seen
    void follow_focus();
    bool key_in_view(Key pressed); //!< a row, the gap and the note
    int controls_top() const;

    std::array<TextField, 52> fields_;
    //! value and label of the monitors, Auto first
    std::vector<std::string> cursor_themes_;
    std::vector<std::string> gtk_themes_;
    //! The applications of the three default-application fields
    std::array<std::vector<AppOption>, 3> applications_;
    std::vector<std::pair<std::string, std::string>> monitor_options_ = {
            {"", "Auto"}};
    TextField search_;
    TextField pick_size_;
    std::string pick_style_;
    std::vector<std::string> pick_styles_;
    std::map<std::string, std::vector<std::string>> styles_cache_;
    StylesFn styles_of_;
    TextField::Measure measure_;
    std::vector<std::string> all_;
    std::vector<std::string> shown_;
    std::vector<Program> programs_;
    std::vector<Program> programs_before_; //!< when the list was opened
    std::vector<PluginRow> plugins_;
    std::vector<PluginRow> plugins_before_; //!< when the list was opened
    PluginRow commands_; //!< the page of the commands of the main menu
    std::vector<std::string> page_values_before_; //!< of the settings shown
    TextField page_edit_;
    size_t plugin_row_ = 0;   //!< the plugin whose settings show
    size_t plugin_first_ = 0; //!< where the list of plugins was
    std::vector<Layout> layouts_;
    std::vector<Layout> layouts_before_;
    std::vector<wm::KeyboardShortcut> shortcuts_ = wm::keyboard_shortcuts();
    std::string find_; //!< typed in the list of the layouts
    std::string status_;
    Metrics metrics_;
    View view_ = View::Form;
    bool plugins_supported_ = true;
    Result result_ = Result::Editing;
    Field focus_ = Field::Theme;
    Section section_ = Section::Appearance;
    Pane pane_ = Pane::Search;
    int width_ = 1;
    int height_ = 1;
    int scroll_ = 0; //!< pixels of the form that are scrolled away at the top
    int sidebar_scroll_ = 0; //!< the same for the panel with the sections
    bool sidebar_focus_ = false;
    size_t selected_ = 0;
    size_t first_ = 0;
    size_t pressed_ = NoTarget;
};

} // namespace tiny::app
