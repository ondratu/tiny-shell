#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "wm/shell_theme.h"
#include "button.h"
#include "container.h"
#include "entry.h"
#include "icon_grid.h"
#include "wm/config.h"
#include "wm/launcher_layout.h"
#include "wm/symbolic_icons.h"
#include "xdg/application_index.h"
#include "xdg/icon_theme.h"

namespace tiny::wm {

/**
 * @short Super: a field for a search and the installed applications below it.
 *
 * The launcher covers the whole screen (see `LauncherLayout`), the panel and
 * the dock added by `keep_above()` stay over it. Every typed letter searches
 * the applications (see `xdg::search_applications`); the found ones are a grid
 * of icons in pages. The arrows move in the grid, Page Up and Page Down turn
 * the pages (so do the wheel and the buttons < and > at the sides of the grid,
 * shown when there is more than one page), Return or a click starts the
 * selected one, Escape closes the launcher. The applications are read when the
 * launcher opens for the first time, the icons when a cell is shown for the
 * first time. The layout follows the screen every time the launcher opens.
 */
class Launcher : public tiny::Popover {
  public:
    Launcher();

    ~Launcher() override;

    void realize(::Window root, int x = 0, int y = 0) override;

    void map_all() override;

    void popup();

    /// Keep a window (the panel, the dock) above the launcher.
    void keep_above(tiny::Widget* widget) { above.push_back(widget); }

    /// The directory that is searched after $XDG_DATA_DIRS, even when the
    /// variable does not list it (e.g. "/usr/pkg/share:/usr/share" on NetBSD).
    void set_local_share(std::string dir) { local_share = std::move(dir); }

    /// The icons of the symbols: an application with no icon gets the generic
    /// one. They must live longer than the launcher.
    void set_icons(SymbolicIcons* icons_arg) { symbols = icons_arg; }

    /// The program (and arguments) that runs the applications with
    /// `Terminal=true`, the command follows it.
    void set_terminal(std::vector<std::string> command)
    {
        terminal = std::move(command);
    }

    void toggle();

    bool is_open() const { return is_maped; }

    /// Close the launcher and forget the search (when it is open).
    void hide();

    /// Give the keyboard back to the search field (after a menu was shown).
    void refocus();

    /// The right button on an application (its desktop file id and the
    /// event); the owner shows a menu.
    std::function<void(const std::string&, const XButtonEvent&)> on_menu;

    /// Close the launcher and forget the search.
    void close(Object* o, const XEvent& e, void* data);

    void search(Object* o, const XEvent& e, void* data);

    void move(Object* o, const XEvent& e, void* data);

    void run(Object* o, const XEvent& e, void* data);

    /// A click on one of the buttons of the pages.
    void turn(Object* o, const XEvent& e, void* data);

    //! A loaded icon; the launcher owns the X resources
    struct Icon {
        Pixmap pixmap = None;
        Picture picture = None;
        int width = 0;
        int height = 0;
    };

    /**
     * @short The icon of the application a window belongs to.
     *
     * The window is matched by its `WM_CLASS` (see
     * `xdg::find_application_of_window`), the size is `shell_theme.icon`. The
     * icon has no picture when no application or no icon is found. It lives
     * as long as the launcher.
     */
    const Icon& application_icon(std::string_view instance,
                                 std::string_view class_name);

    /// The application of a window by its `WM_CLASS`, null when none matches.
    const xdg::Application* find_application(std::string_view instance,
                                             std::string_view class_name);

    /// The installed application with a desktop file id, null when none.
    const xdg::Application* find_application(const std::string& id);

    /// The installed applications, sorted by name (read on the first call).
    const std::vector<xdg::Application>& applications();

    /// An icon of the icon theme by its name (the `Icon` of an application),
    /// see `application_icon(app, size)`.
    const Icon& named_icon(const std::string& icon_name, int size);

    /// The icon of an application in the size of the dock, see
    /// `application_icon`.
    const Icon& application_icon(const xdg::Application& app);

    /// The icon of an application in another size (Alt + Tab shows big ones).
    /// It has no picture when the theme has no icon; it lives as long as the
    /// launcher.
    const Icon& application_icon(const xdg::Application& app, int size);

    /// Start the application with a desktop file id, like Return does in the
    /// launcher. False when it is not installed or does not start.
    bool launch(const std::string& id);

    /**
     * The application is about to start: the owner makes the id for the
     * startup notification (`DESKTOP_STARTUP_ID`) and starts to watch for its
     * window. Asked only for an application with `StartupNotify=true`.
     */
    std::function<std::string(const xdg::Application&)> begin_startup;

    /// The application did not start: the id of `begin_startup` is not needed
    std::function<void(const std::string&)> cancel_startup;

    /// An application was started (its desktop file id); its window is yet to
    /// come
    std::function<void(const std::string&)> on_started;

    /// The names of the actions of the application (empty when it has none or
    /// is not installed), in the order of the desktop file.
    std::vector<std::string> action_names(const std::string& id);

    /// Start an action of the application (a position in `action_names`).
    bool launch_action(const std::string& id, size_t number);

    //! The monitor that the launcher covers; without it the root window
    void set_screen(const tiny::Rect& monitor);

  private:
    std::vector<std::string> terminal = Config().terminal;
    tiny::Rect screen = {0, 0, 0, 0}; //!< set by the owner, empty: the root
    tiny::Rect placed = {0, 0, 0, 0}; //!< where the window is

    void relayout();
    void arrange(const LauncherLayout& next);
    void update_buttons();
    void free_icons();
    void load();
    void find();
    tiny::IconGrid::Item item_of(size_t row);
    const Icon& icon_of(const xdg::Application& app);
    Icon load_icon(const std::string& name, int size) const;
    static void free_icons(::Display* x_display,
                           std::map<std::string, Icon>& list);
    void remember(const std::string& id);
    //! Start an application (with the command `exec` when it is not empty,
    //! see `xdg::launch`) and remember it; why it did not start goes to stderr
    bool start(const xdg::Application& app, std::string_view exec = {});

    tiny::Entry entry;
    tiny::IconGrid grid;
    tiny::LabelButton prev_page;
    tiny::LabelButton next_page;
    LauncherLayout layout;
    std::vector<tiny::Widget*> above;

    ::Window root_window = None;
    bool loaded = false;
    std::string local_share = xdg::local_share_dir;
    SymbolicIcons* symbols = nullptr;
    xdg::ApplicationIndex index;
    std::unique_ptr<xdg::IconTheme> icon_theme;
    std::map<std::string, Icon> icons;        //!< by the id of the application
    std::map<std::string, Icon> window_icons; //!< the same for the windows
    std::map<std::string, Icon> sized_icons;  //!< by the id and the size
    std::map<std::string, Icon> named_icons;  //!< by the name and the size
    std::vector<size_t> found;                //!< indexes into the applications
    std::vector<std::string> recent;          //!< ids, the latest first
};

} // namespace tiny::wm
