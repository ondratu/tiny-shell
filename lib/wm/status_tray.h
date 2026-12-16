#pragma once

#include <X11/Xlib.h>
#include <X11/extensions/Xrender.h>

#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "object.h"
#include "timers.h"
#include "widget.h"
#include "wm/dbus_menu.h"
#include "wm/status_notifier.h"
#include "wm/symbolic_icons.h"
#include "wm/tray_menu.h"
#include "xdg/icon_theme.h"

namespace tiny::wm {

class Panel;

//! The icon of one item in the panel
class StatusIcon : public tiny::Widget {
  public:
    explicit StatusIcon(std::string key);

    ~StatusIcon() override;

    int get_border() const override { return 0; }

    void set_events(long mask = 0) override;

    const std::string& get_key() const { return key; }

    //! The picture to show, nothing leaves the icon empty
    void set_picture(const std::optional<image::Image>& source);

    bool has_picture() const { return picture != None; }

    void restyle() override;

    //! The pointer entered (true) or left; the owner can show more than this
    //! icon as hovered
    std::function<void(bool)> on_hover;

    //! Draw as the pointer is over (or not) without it being so
    void set_hover(bool over);

    bool is_hovered() const { return hover; }

    //! A click of the buttons 1 to 3 (at the release) or the wheel, 4 to 7
    std::function<void(const XButtonEvent&)> on_button;

  private:
    void draw();
    void on_event(const XEvent& e);
    void free_picture();

    std::string key;
    Pixmap pixmap = None;
    Picture picture = None;
    int picture_width = 0;
    int picture_height = 0;
    bool hover = false;
};

/**
 * @short The icons of `StatusNotifier` in the panel, next to the ones of the
 * XEMBED tray, and their menus.
 *
 * A left click activates the item (or opens its menu when it has nothing
 * else), a middle click is its secondary action, a right click opens its menu
 * and the wheel scrolls it. A passive item is not shown.
 */
class StatusTray : public tiny::Object {
  public:
    //! Makes the icon theme where the named icons are looked for
    using ThemeSource = std::function<std::unique_ptr<xdg::IconTheme>()>;

    //! The panel (realized), the notifier, the icons and the timers must live
    //! longer than the tray. The theme is made for the first icon: it takes
    //! memory that a shell without status icons does not need.
    StatusTray(Panel& panel, ::Window root, StatusNotifier& notifier,
               SymbolicIcons& symbols, tiny::Timers& timers,
               ThemeSource theme_source);

    ~StatusTray() override;

    //! The monitor of the panel, for the menus
    void set_screen(const tiny::Rect& area) { menu.set_screen(area); }

    //! The colors changed
    void restyle();

    //! Close the menu when it is open
    void close_menu();

    //! The icons that are shown
    size_t size() const { return icons.size(); }

    StatusIcon* find(const std::string& key) const;

    TrayMenu& get_menu() { return menu; }

  private:
    void update(const StatusItem& item);
    void remove(const std::string& key);
    void draw_icon(StatusIcon& icon, const StatusItem& item);
    void on_button(const std::string& key, const XButtonEvent& e);
    void open_menu(const std::string& key, const XButtonEvent& e);
    void show_menu();
    //! Where the menu of the item opens: the middle and the bottom of its icon
    void anchor_of(const std::string& key, const XButtonEvent& e, int& x,
                   int& top) const;
    void choose(const MenuRow& row, Time time);

    Panel& panel;
    ::Display* display;
    ::Window root;
    StatusNotifier& notifier;
    SymbolicIcons& symbols;
    tiny::Timers& timers;
    ThemeSource theme_source;
    std::unique_ptr<xdg::IconTheme> theme; //!< null before the first icon
    std::vector<std::unique_ptr<StatusIcon>> icons; //!< in the order shown

    TrayMenu menu;
    std::unique_ptr<DbusMenu> client; //!< of the menu that is open or asked for
    std::string menu_key;
    std::set<int> open_submenus;
    bool want_open = false; //!< the menu opens when it has come
    int menu_x = 0;
    int menu_top = 0;
    tiny::Timers::Id later = 0; //!< work that waits for the end of an event
    //! Replies that come after the tray is gone see it is
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
};

} // namespace tiny::wm
