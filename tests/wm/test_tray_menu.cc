#include "wm_helpers.h"
#include "wm/shell_theme.h"

#include <string>
#include <vector>

#include "wm/tray_menu.h"

using tiny::wm::MenuRow;
using tiny::wm::shell_theme;
using tiny::wm::TrayMenu;
using tiny::wm::TrayMenuItem;

namespace {

MenuRow row(int id, const std::string& text, bool enabled = true, int depth = 0)
{
    return {id, text, depth, false, enabled, false};
}

MenuRow line()
{
    return {0, "", 0, true, false, false};
}

class TrayMenuTest : public ::testing::Test {
  protected:
    TrayMenuTest()
    {
        menu.realize(root_window());
        menu.set_screen({0, 0, 800, 600});
        menu.on_choose = [this](const MenuRow& chosen_row, Time time) {
            chosen.push_back(chosen_row.id);
            at = time;
        };
        menu.on_hide = [this] { ++hidden; };
    }

    //! A click of the button on the item, as the server tells it
    void click(size_t index, unsigned button = Button1, bool inside = true)
    {
        TrayMenuItem& item = menu.item(index);
        if (inside) {
            send(item.get_window(), make_event(EnterNotify));
        } else {
            send(item.get_window(), make_event(LeaveNotify));
        }
        XEvent press = make_event(ButtonPress);
        press.xbutton.button = button;
        send(item.get_window(), press);
        XEvent release = make_event(ButtonRelease);
        release.xbutton.button = button;
        release.xbutton.time = 77;
        send(item.get_window(), release);
    }

    int top(size_t index)
    {
        XSync(tiny::get_display(), False);
        return attributes_of(menu.item(index)).y;
    }

    const ShellFonts fonts;
    TrayMenu menu;
    std::vector<int> chosen;
    Time at = 0;
    int hidden = 0;
};

TEST_F(TrayMenuTest, the_rows_are_one_under_another_with_lines_between)
{
    menu.set_rows({row(1, "Open"), line(), row(2, "Quit", true, 1)});
    menu.open_at(400, 30);

    ASSERT_EQ(menu.size(), 2u);
    const int item = shell_theme.popup_item_height;
    EXPECT_EQ(top(0), 0);
    EXPECT_EQ(top(1), item + shell_theme.menu_separator);
    const XWindowAttributes attrs = attributes_of(menu);
    EXPECT_EQ(attrs.map_state, IsViewable);
    EXPECT_EQ(attrs.height, 2 * item + shell_theme.menu_separator);
    EXPECT_EQ(attrs.width, shell_theme.menu_width);
    EXPECT_EQ(attrs.y, 30);
    EXPECT_EQ(attrs.x + (attrs.width + 2 * attrs.border_width) / 2, 400);
    EXPECT_EQ(menu.item(1).get_row().text, "Quit");
}

TEST_F(TrayMenuTest, the_menu_stays_on_the_screen)
{
    menu.set_rows({row(1, "Open")});
    menu.open_at(799, 30);
    XSync(tiny::get_display(), False);
    const XWindowAttributes right = attributes_of(menu);
    EXPECT_EQ(right.x + right.width + 2 * right.border_width, 800);
    menu.unmap();
    usleep(250000); // a popup that was just closed does not open again
    menu.open_at(0, 30);
    XSync(tiny::get_display(), False);
    EXPECT_EQ(attributes_of(menu).x, 0);
}

TEST_F(TrayMenuTest, a_long_text_makes_the_menu_wider_but_not_too_wide)
{
    menu.set_rows({row(1, std::string(60, 'm'))});
    menu.open_at(400, 30);
    XSync(tiny::get_display(), False);
    EXPECT_EQ(attributes_of(menu).width, 400); // half of the screen
}

TEST_F(TrayMenuTest, a_click_chooses_an_enabled_row)
{
    menu.set_rows({row(1, "Open"), row(2, "Off", false)});
    menu.open_at(400, 30);
    click(0);
    click(1);                 // disabled
    click(0, Button1, false); // released outside
    EXPECT_EQ(chosen, std::vector<int>{1});
    EXPECT_EQ(at, 77u);
}

TEST_F(TrayMenuTest, a_menu_higher_than_the_screen_is_scrolled_by_the_wheel)
{
    const int item = shell_theme.popup_item_height;
    std::vector<MenuRow> rows;
    rows.reserve(40);
    for (int i = 0; i < 40; ++i) {
        rows.push_back(row(i, "row"));
    }
    menu.set_screen({0, 0, 800, 30 + 10 * item});
    menu.set_rows(rows);
    menu.open_at(400, 30);
    XSync(tiny::get_display(), False);
    EXPECT_LE(attributes_of(menu).height, 10 * item);

    click(0, Button4); // already at the top
    EXPECT_EQ(menu.first_row(), 0u);
    click(0, Button5);
    click(1, Button5);
    EXPECT_EQ(menu.first_row(), 2u);
    EXPECT_EQ(top(2), 0);
    EXPECT_TRUE(chosen.empty()); // the wheel chooses nothing
    menu.scroll(1000);
    XSync(tiny::get_display(), False);
    const int height = attributes_of(menu).height;
    // the last row is reached and the menu stays filled
    EXPECT_EQ(top(39) + item, height);
    menu.scroll(-1000);
    EXPECT_EQ(top(0), 0);
}

TEST_F(TrayMenuTest, the_rows_change_while_it_is_open)
{
    menu.set_rows({row(1, "Open")});
    menu.open_at(400, 30);
    menu.set_rows({row(1, "Open"), row(2, "More"), line(), row(3, "Quit")});
    XSync(tiny::get_display(), False);
    EXPECT_EQ(menu.size(), 3u);
    EXPECT_EQ(attributes_of(menu.item(2)).map_state, IsViewable);
    EXPECT_EQ(attributes_of(menu).height,
              3 * shell_theme.popup_item_height + shell_theme.menu_separator);
}

TEST_F(TrayMenuTest, an_open_menu_that_gets_wider_stays_on_the_screen)
{
    menu.set_rows({row(1, "Open")});
    menu.open_at(799, 30);
    menu.set_rows({row(1, std::string(60, 'm'))});
    XSync(tiny::get_display(), False);
    const XWindowAttributes attrs = attributes_of(menu);
    EXPECT_EQ(attrs.width, 400);
    EXPECT_EQ(attrs.x + attrs.width + 2 * attrs.border_width, 800);
    EXPECT_EQ(attrs.y, 30);
}

TEST_F(TrayMenuTest, closing_it_is_told_once)
{
    menu.set_rows({row(1, "Open")});
    menu.open_at(400, 30);
    menu.unmap();
    menu.unmap();
    EXPECT_EQ(hidden, 1);
}

TEST(TrayMenuLifeTest, a_menu_that_is_not_realized_takes_no_rows)
{
    TrayMenu menu;
    menu.set_rows({row(1, "Open")});
    EXPECT_EQ(menu.size(), 0u);
}

} // namespace
