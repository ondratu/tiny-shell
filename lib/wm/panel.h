#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "container.h"
#include "button.h"
#include "wm/applications_menu.h"
#include "wm/panel_layout.h"
#include "wm/panel_overflow.h"
#include "wm/symbolic_icons.h"

namespace tiny::wm {

class DockLine;

/**
 * @short The main menu of the panel: the programs of the session and the
 * ways to leave it.
 *
 * The items are in groups with a line between them: About; Settings;
 * Applications and Terminal; Force Quit; Suspend, Hibernate, Restart and
 * Shutdown; Lock Screen and Logout. Suspend and Hibernate are shown only when
 * asked for (`set_sleep_items()`). The owner connects `on_click` of the items
 * (and hides the menu).
 */
class MainMenu : public tiny::Popover {
  public:
    MainMenu();

    ~MainMenu() override;

    void realize(::Window parent, int x = 0, int y = 0) override;

    //! Without the items that are not shown
    void map_all() override;

    //! The menu is opened
    std::function<void()> on_open;

    //! Which of Suspend and Hibernate the menu has; none at the start
    void set_sleep_items(bool with_suspend, bool with_hibernate);

    tiny::LabelButton about;
    tiny::LabelButton settings;
    tiny::LabelButton applications;
    tiny::LabelButton terminal;
    tiny::LabelButton force_quit;
    tiny::LabelButton suspend;
    tiny::LabelButton hibernate;
    tiny::LabelButton restart;
    tiny::LabelButton shutdown;
    tiny::LabelButton lock;
    tiny::LabelButton logout;

  private:
    //! Put the items and the lines at their places and size the menu
    void arrange();
    bool shown(const tiny::LabelButton& item) const;

    std::vector<std::unique_ptr<DockLine>> lines;
    bool has_suspend = false;
    bool has_hibernate = false;
};

/**
 * @short The button of the main menu: the logo of the shell that opens the
 * menu.
 *
 * It is drawn from the icon `start-here` in the color of the text. Without
 * the icon (the data files are not installed) it shows the text.
 */
class LogoButton : public tiny::MenuButton {
  public:
    LogoButton(int width, int height, const std::string& text);

    ~LogoButton() override;

    //! The icons to draw from, or null for the text; they must live longer
    void set_icons(SymbolicIcons* icons_arg) { icons = icons_arg; }

    //! Is there an icon to draw?
    bool has_logo() const;

    //! Repaints at once, with the colors of the new variant: the icon is drawn
    //! over the window, so it must not wait for an Expose that may not come
    void restyle() override;

  protected:
    void on_expose(const XEvent& e, void* data) override;

  private:
    SymbolicIcons* icons = nullptr;
};

/**
 * @short The panel at the top of the screen.
 *
 * The main menu and Applications are at the left, the widgets that are added
 * (`add_applet()`) are placed by `layout_panel()`: by their group and, in a
 * group, by their rank, so it does not matter when they are added.
 */
class Panel : public tiny::Box {
  public:
    Panel();

    ~Panel() override;

    //! No border: it would be drawn on the monitor next to the panel
    int get_border() const override { return 0; }

    void realize(::Window root, int x = 0, int y = 0) override;

    //! Also the widgets that have a place, not the others
    void map_all() override;

    //! An applet or the button Applications leaves the panel
    void remove(tiny::Widget* widget) override;

    //! Put the panel along the top edge of a monitor
    void place(const tiny::Rect& monitor);

    //! The icons for the logo and the menu of the applications; call before
    //! `realize()`, they must live longer
    void set_icons(SymbolicIcons* icons)
    {
        logo.set_icons(icons);
        menu_applications.set_icons(icons);
    }

    /**
     * @short Show the button Applications with the menu of the applications
     * next to the button of the main menu, or take it away.
     *
     * The panel must be realized. It is not there until this is called.
     */
    void set_applications_menu(bool shown);

    //! Is the button Applications in the panel?
    bool has_applications_menu() const { return applications_shown; }

    //! `[panel] clock_position`: where the widgets of the group `Clock` are
    void set_clock_position(ClockPosition position);

    /**
     * @short Put a small widget (a clock, a monitor...) in the panel.
     *
     * The panel must be realized. The applet is realized by the panel. In its
     * group the one with the lower rank is nearer to the edge of the screen
     * (at the left side: more to the left), with the same rank the one added
     * first. `label` names it in the list of what has no room.
     * `on_no_place` is called while it has no place (hidden or no room), e.g.
     * to close its window. The caller owns the applet and must remove it
     * (`remove()`) or keep it alive as long as the panel.
     */
    void add_applet(tiny::Widget* applet,
                    PanelGroup group = PanelGroup::Plugins, int rank = 0,
                    const std::string& label = "",
                    std::function<void()> on_no_place = nullptr);

    //! Hide an applet or show it again; a hidden one takes no place
    void set_applet_shown(const tiny::Widget* applet, bool shown);

    //! Has the applet a place, i.e. is it shown and is there room for it?
    bool has_place(const tiny::Widget* applet) const;

    //! Close the list of the button `»`
    void close_overflow_list() { more.list.unmap(); }

    //! The button `»` of what has no room
    const OverflowButton& get_overflow_button() const { return more; }

  private:
    struct Applet {
        tiny::Widget* widget;
        PanelGroup group = PanelGroup::Plugins;
        int rank = 0;
        std::string label;
        std::function<void()> on_no_place;
        bool shown = true; //!< see `set_applet_shown()`
        std::optional<int> x =
                std::nullopt; //!< its place; nothing when it has none
    };

    //! Place the applets and map the ones that have a place
    void arrange();
    //! The lines of the list of what has no room
    std::vector<std::string> left_out() const;

    LogoButton logo;
    tiny::MenuButton applications;
    bool applications_shown = false;
    OverflowButton more;
    bool overflowing = false;
    std::vector<Applet> applets; //!< by group and rank
    ClockPosition clock_position = ClockPosition::Center;

  public:
    MainMenu menu_main;
    ApplicationsMenu menu_applications;

    //! The button that opens the menu of the applications
    tiny::MenuButton& get_applications_button() { return applications; }
};

} // namespace tiny::wm
