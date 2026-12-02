#pragma once

#include <X11/Xlib.h>

#include <functional>
#include <memory>
#include <vector>

#include "button.h"
#include "container.h"
#include "wm/dbus_menu.h"

namespace tiny::wm {

//! A row of a `TrayMenu`: a button without a border; a disabled one can't be
//! chosen. The wheel over it scrolls the menu.
class TrayMenuItem : public tiny::LabelButton {
  public:
    TrayMenuItem(int width, int height, const MenuRow& row);
    ~TrayMenuItem() override;

    void set_events(long mask = 0) override;

    const MenuRow& get_row() const { return row; }

    //! Chosen by a click at the time of the X server
    std::function<void(Time)> on_choose;
    //! The wheel: -1 up, 1 down
    std::function<void(int)> on_wheel;

  protected:
    void on_button_release(const XEvent& e, void* data) override;

  private:
    void on_button_press(const XEvent& e) const;

    MenuRow row;
};

/**
 * @short The menu of a status icon, under the panel.
 *
 * A popover with the rows of the menu of the program, with lines between its
 * groups. A menu that is higher than the screen is scrolled by the wheel.
 */
class TrayMenu : public tiny::Popover {
  public:
    TrayMenu();

    ~TrayMenu() override;

    //! The monitor the menu stays in
    void set_screen(const tiny::Rect& area) { screen = area; }

    /**
     * @short The rows to show, also while the menu is open.
     *
     * Not from inside of `on_choose`: the rows that exist are destroyed.
     */
    void set_rows(const std::vector<MenuRow>& rows);

    //! Show the menu under (x, top), x in its middle, inside of the screen
    void open_at(int x, int top);

    void unmap() override;

    //! Move the rows by this many, down for a positive number
    void scroll(int rows);

    //! The number of the rows that can be chosen or not, without the lines
    size_t size() const { return items.size(); }

    TrayMenuItem& item(size_t index) { return *items.at(index); }

    //! The first row that is at the top of a scrolled menu
    size_t first_row() const { return first; }

    //! A row was clicked
    std::function<void(const MenuRow&, Time)> on_choose;
    //! The menu was closed
    std::function<void()> on_hide;

  private:
    //! Put the rows where they belong and size the menu
    void arrange();
    //! Where the menu starts: its middle at `anchor_x`, inside of the screen
    int left_edge() const;

    std::vector<std::unique_ptr<TrayMenuItem>> items;
    std::vector<std::unique_ptr<tiny::Widget>> lines;
    std::vector<tiny::Widget*> order; //!< items and lines from the top
    std::vector<int> heights;         //!< of `order`, a line with its space
    size_t first = 0;
    tiny::Rect screen = {0, 0, 0, 0};
    int anchor_x = 0;
    int anchor_top = 0;
    int content_width = 1;
};

} // namespace tiny::wm
