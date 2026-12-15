#include "wm_helpers.h"
#include "wm/shell_theme.h"

#include "label.h"
#include "wm/panel.h"
#include "wm/symbolic_icons.h"

// ---- MainMenu ----

TEST(MainMenuTest, realize_stacks_the_items_in_groups_with_lines_between)
{
    tiny::wm::MainMenu menu;

    menu.realize(root_window());

    const int item = tiny::wm::shell_theme.popup_item_height;
    const int gap = tiny::wm::shell_theme.menu_separator;
    const auto top = [](const tiny::Widget& widget) {
        return attributes_of(widget).y;
    };
    EXPECT_EQ(top(menu.about), 0);
    EXPECT_EQ(top(menu.settings), item + gap);
    EXPECT_EQ(top(menu.applications), 2 * item + 2 * gap);
    EXPECT_EQ(top(menu.terminal), 3 * item + 2 * gap);
    EXPECT_EQ(top(menu.force_quit), 4 * item + 3 * gap);
    EXPECT_EQ(top(menu.restart), 5 * item + 4 * gap);
    EXPECT_EQ(top(menu.shutdown), 6 * item + 4 * gap);
    EXPECT_EQ(top(menu.lock), 7 * item + 5 * gap);
    EXPECT_EQ(top(menu.logout), 8 * item + 5 * gap);
    // the items, Suspend and Hibernate that are not shown, and the lines
    EXPECT_EQ(children_of(menu.get_window()).size(), 16u);
}

TEST(MainMenuTest, suspend_and_hibernate_set_before_realize_are_in_the_menu)
{
    tiny::wm::MainMenu menu;
    menu.set_sleep_items(true, true);

    menu.realize(root_window());
    XSync(tiny::get_display(), False);

    const int item = tiny::wm::shell_theme.popup_item_height;
    const int gap = tiny::wm::shell_theme.menu_separator;
    EXPECT_EQ(attributes_of(menu.suspend).y, 5 * item + 4 * gap);
    EXPECT_EQ(attributes_of(menu.hibernate).y, 6 * item + 4 * gap);
    EXPECT_EQ(attributes_of(menu.restart).y, 7 * item + 4 * gap);
    EXPECT_EQ(attributes_of(menu).height, 11 * item + 5 * gap);
    EXPECT_EQ(menu.suspend.get_text(), "Suspend");
    EXPECT_EQ(menu.hibernate.get_text(), "Hibernate");
}

TEST(MainMenuTest, is_as_high_as_the_items_and_the_gaps)
{
    tiny::wm::MainMenu menu;

    menu.realize(root_window());

    EXPECT_EQ(attributes_of(menu).height,
              9 * tiny::wm::shell_theme.popup_item_height +
                      5 * tiny::wm::shell_theme.menu_separator);
    EXPECT_EQ(attributes_of(menu).width, tiny::wm::shell_theme.menu_width);
}

TEST(MainMenuTest, realize_twice_keeps_one_set_of_lines)
{
    tiny::wm::MainMenu menu;

    menu.realize(root_window());
    menu.realize(root_window());

    EXPECT_EQ(children_of(menu.get_window()).size(), 16u);
}

TEST(MainMenuTest, items_have_no_border)
{
    tiny::wm::MainMenu menu;

    menu.realize(root_window());

    EXPECT_EQ(attributes_of(menu.settings).border_width, 0);
    EXPECT_EQ(attributes_of(menu.logout).border_width, 0);
    EXPECT_EQ(attributes_of(menu.logout).width,
              tiny::wm::shell_theme.menu_width);
}

TEST(MainMenuTest, buttons_have_labels)
{
    const tiny::wm::MainMenu menu;

    EXPECT_EQ(menu.about.get_text(), "About Tiny Shell");
    EXPECT_EQ(menu.settings.get_text(), "Settings");
    EXPECT_EQ(menu.applications.get_text(), "Applications");
    EXPECT_EQ(menu.terminal.get_text(), "Terminal");
    EXPECT_EQ(menu.force_quit.get_text(), "Force Quit");
    EXPECT_EQ(menu.restart.get_text(), "Restart");
    EXPECT_EQ(menu.shutdown.get_text(), "Shutdown");
    EXPECT_EQ(menu.lock.get_text(), "Lock Screen");
    EXPECT_EQ(menu.logout.get_text(), "Logout");
}

TEST(MainMenuTest, a_click_on_an_item_is_signalled)
{
    const WidgetFont font;
    const ShellFonts shell_fonts;
    tiny::wm::MainMenu menu;
    Recorder recorder;
    menu.logout.on_click.connect(recorder.slot());
    menu.realize(root_window());

    send(menu.logout, EnterNotify); // a click counts only on hover
    send(menu.logout, ButtonRelease);

    EXPECT_EQ(recorder.calls, 1);
    EXPECT_EQ(recorder.last_owner, &menu.logout);
}

// ---- Panel ----

TEST(PanelTest, realize_stretches_panel_over_the_root_window)
{
    tiny::wm::Panel panel;

    panel.realize(root_window(), 0, 0);

    const XWindowAttributes root = attributes_of(root_window());
    const XWindowAttributes attrs = attributes_of(panel);
    EXPECT_EQ(attrs.width, root.width);
    EXPECT_EQ(attrs.height, tiny::wm::shell_theme.panel);
}

TEST(PanelTest, realize_puts_the_main_menu_button_to_the_left)
{
    tiny::wm::Panel panel;

    panel.realize(root_window(), 0, 0);

    ASSERT_EQ(children_of(panel.get_window()).size(), 1u);
    const ::Window main = child_at(panel.get_window(), 0, 0);
    ASSERT_NE(main, 0u);
    EXPECT_EQ(attributes_of(main).width, 200);
}

TEST(PanelTest, realize_creates_the_menu_in_the_root_window)
{
    tiny::wm::Panel panel;

    panel.realize(root_window(), 0, 0);

    EXPECT_TRUE(panel.menu_main.get_realized());
    EXPECT_EQ(panel.menu_main.get_parent_window(), root_window());
}

TEST(PanelTest, the_menu_stays_hidden_until_the_button_is_used)
{
    tiny::wm::Panel panel;

    panel.realize(root_window(), 0, 0);

    EXPECT_EQ(attributes_of(panel.menu_main).map_state, IsUnmapped);
}

TEST(PanelTest, main_menu_button_click_opens_the_main_menu)
{
    const WidgetFont font;
    const ShellFonts shell_fonts;
    tiny::wm::Panel panel;
    panel.realize(root_window(), 0, 0);
    panel.map_all();
    const ::Window main = child_at(panel.get_window(), 0, 0);
    ASSERT_NE(main, 0u);

    send(main, make_event(EnterNotify));
    send(main, make_event(ButtonRelease));

    EXPECT_EQ(attributes_of(panel.menu_main).map_state, IsViewable);
}

// ---- the menu of the applications ----

TEST(PanelApplicationsTest, there_is_no_button_until_it_is_asked_for)
{
    tiny::wm::Panel panel;

    panel.realize(root_window(), 0, 0);

    EXPECT_FALSE(panel.has_applications_menu());
    EXPECT_EQ(children_of(panel.get_window()).size(), 1u);
    EXPECT_TRUE(panel.menu_applications.get_realized());
    EXPECT_EQ(panel.menu_applications.get_parent_window(), root_window());
}

TEST(PanelApplicationsTest, the_button_is_next_to_the_main_menu)
{
    const ShellFonts shell_fonts;
    tiny::wm::Panel panel;
    panel.realize(root_window(), 0, 0);
    panel.map_all();

    panel.set_applications_menu(true);

    EXPECT_TRUE(panel.has_applications_menu());
    const tiny::MenuButton& button = panel.get_applications_button();
    const XWindowAttributes attrs = attributes_of(button);
    EXPECT_EQ(attrs.x, tiny::wm::shell_theme.panel_app_width);
    EXPECT_EQ(attrs.border_width, 0);
    EXPECT_EQ(attrs.map_state, IsViewable);
    // as wide as the text and the margins
    EXPECT_EQ(attrs.width,
              button.text_width() + 2 * tiny::wm::shell_theme.menu_padding);
    EXPECT_EQ(button.get_text(), "Applications");
}

TEST(PanelApplicationsTest, the_button_can_be_taken_away_and_given_back)
{
    const ShellFonts shell_fonts;
    tiny::wm::Panel panel;
    panel.realize(root_window(), 0, 0);
    panel.map_all();
    panel.set_applications_menu(true);
    panel.set_applications_menu(true); // twice is once

    panel.set_applications_menu(false);
    panel.set_applications_menu(false);

    EXPECT_FALSE(panel.has_applications_menu());
    EXPECT_EQ(attributes_of(panel.get_applications_button()).map_state,
              IsUnmapped);
    tiny::Label label(60, 20);
    panel.add_applet(&label, tiny::wm::PanelGroup::Left);
    EXPECT_EQ(attributes_of(label).x, tiny::wm::shell_theme.panel_app_width);

    panel.set_applications_menu(true);

    // the button stays next to the main menu, the applet moves
    EXPECT_EQ(attributes_of(panel.get_applications_button()).x,
              tiny::wm::shell_theme.panel_app_width);
    EXPECT_EQ(attributes_of(label).x,
              tiny::wm::shell_theme.panel_app_width +
                      attributes_of(panel.get_applications_button()).width);
    EXPECT_EQ(attributes_of(panel.get_applications_button()).map_state,
              IsViewable);
}

TEST(PanelApplicationsTest, a_click_on_the_button_opens_the_menu_under_it)
{
    const WidgetFont font;
    const ShellFonts shell_fonts;
    tiny::wm::Panel panel;
    panel.realize(root_window(), 0, 0);
    panel.map_all();
    panel.set_applications_menu(true);
    const tiny::MenuButton& button = panel.get_applications_button();

    XEvent e = make_event(ButtonRelease);
    e.xbutton.x_root = tiny::wm::shell_theme.panel_app_width + 5;
    e.xbutton.x = 5;
    send(button.get_window(), make_event(EnterNotify));
    send(button.get_window(), e);

    EXPECT_EQ(attributes_of(panel.menu_applications).map_state, IsViewable);
    EXPECT_EQ(attributes_of(panel.menu_applications).x,
              tiny::wm::shell_theme.panel_app_width);
}

TEST(PanelApplicationsTest, the_menu_is_closed_with_the_button)
{
    const WidgetFont font;
    const ShellFonts shell_fonts;
    tiny::wm::Panel panel;
    panel.realize(root_window(), 0, 0);
    panel.map_all();
    panel.set_applications_menu(true);
    panel.menu_applications.popup(0, 0);

    panel.set_applications_menu(false);

    EXPECT_EQ(attributes_of(panel.menu_applications).map_state, IsUnmapped);
}

TEST(PanelApplicationsTest, a_panel_that_is_not_realized_refuses_it)
{
    tiny::wm::Panel panel;

    panel.set_applications_menu(true);

    EXPECT_FALSE(panel.has_applications_menu());
}

// ---- applets ----

TEST(PanelAppletTest, an_applet_at_the_right_is_at_the_right_edge)
{
    tiny::wm::Panel panel;
    panel.realize(root_window(), 0, 0);
    tiny::Label clock(80, 20, "12:00");

    panel.add_applet(&clock);

    EXPECT_TRUE(clock.get_realized());
    EXPECT_EQ(clock.get_parent_window(), panel.get_window());
    // a box ends one pixel before its width
    EXPECT_EQ(attributes_of(clock).x + 80 + 1, attributes_of(panel).width);
}

TEST(PanelAppletTest, the_next_applet_is_beside_the_first_one)
{
    tiny::wm::Panel panel;
    panel.realize(root_window(), 0, 0);
    tiny::Label first(80, 20);
    tiny::Label second(50, 20);

    panel.add_applet(&first);
    panel.add_applet(&second);

    EXPECT_EQ(attributes_of(first).x + 80 + 1, attributes_of(panel).width);
    EXPECT_EQ(attributes_of(second).x + 50, attributes_of(first).x);
}

TEST(PanelAppletTest, an_applet_at_the_left_is_after_the_main_menu_button)
{
    const WidgetFont font;
    const ShellFonts shell_fonts;
    tiny::wm::Panel panel;
    panel.realize(root_window(), 0, 0);
    tiny::Label label(60, 20);

    panel.add_applet(&label, tiny::wm::PanelGroup::Left);

    EXPECT_EQ(attributes_of(label).x, tiny::wm::shell_theme.panel_app_width);
}

TEST(PanelAppletTest, an_applet_of_a_shown_panel_is_shown)
{
    tiny::wm::Panel panel;
    panel.realize(root_window(), 0, 0);
    panel.map_all();
    tiny::Label label(60, 20);

    panel.add_applet(&label);

    EXPECT_EQ(attributes_of(label).map_state, IsViewable);
}

TEST(PanelAppletTest, an_applet_needs_a_realized_panel)
{
    tiny::wm::Panel panel;
    tiny::Label label(60, 20);

    panel.add_applet(&label);

    EXPECT_FALSE(label.get_realized());
}

// ---- scaling (the scale of the theme) ----

class PanelScaledTest : public ::testing::Test {
  protected:
    void SetUp() override { tiny::wm::shell_theme.scale(2); }

    void TearDown() override { tiny::wm::shell_theme.scale(1); }
};

TEST_F(PanelScaledTest, main_menu_is_scaled)
{
    tiny::wm::MainMenu menu;

    menu.realize(root_window());

    const XWindowAttributes attrs = attributes_of(menu);
    EXPECT_EQ(attrs.width, 400);
    EXPECT_EQ(attrs.height, 9 * 60 + 5 * 16);
}

TEST_F(PanelScaledTest, main_menu_buttons_are_scaled_and_stacked)
{
    tiny::wm::MainMenu menu;

    menu.realize(root_window());

    EXPECT_EQ(attributes_of(menu.logout).width, 400);
    EXPECT_EQ(attributes_of(menu.logout).height, 60);
    EXPECT_EQ(child_at(menu.get_window(), 0, 6 * 60 + 4 * 16),
              menu.shutdown.get_window());
    EXPECT_EQ(child_at(menu.get_window(), 0, 7 * 60 + 5 * 16),
              menu.lock.get_window());
    EXPECT_EQ(child_at(menu.get_window(), 0, 8 * 60 + 5 * 16),
              menu.logout.get_window());
}

TEST_F(PanelScaledTest, panel_height_is_scaled)
{
    const tiny::wm::Panel panel;

    EXPECT_EQ(panel.get_height(), 60u);
}

TEST(PanelAppletTest, a_null_or_added_applet_is_refused)
{
    tiny::wm::Panel panel;
    panel.realize(root_window(), 0, 0);
    tiny::Label label(60, 20);

    panel.add_applet(nullptr);
    panel.add_applet(&label);
    const int x = attributes_of(label).x;
    panel.add_applet(&label);

    EXPECT_EQ(attributes_of(label).x, x);
}

// ---- The logo ----

TEST(PanelTest, the_logo_is_a_square_button_in_the_color_of_the_text)
{
    const IconFiles files({"start-here"});
    tiny::wm::SymbolicIcons icons(tiny::get_display(), root_window(),
                                  {files.dir()});
    tiny::wm::Panel panel;
    panel.set_icons(&icons);

    panel.realize(root_window(), 0, 0);
    panel.map_all();

    const ::Window main = child_at(panel.get_window(), 0, 0);
    ASSERT_NE(main, 0u);
    const int side = tiny::wm::shell_theme.panel;
    const int width = side * 3 / 5 * 2; // the icon and its half at both sides
    EXPECT_EQ(attributes_of(main).width, width);
    EXPECT_EQ(attributes_of(main).border_width, 0);
    send(main, make_event(Expose));
    const Image img(main, width, side);
    const auto normal = static_cast<uint8_t>(tiny::Style::State::Normal);
    EXPECT_EQ(img.at(width / 2, side / 2), tiny::theme.widget.get_fg(normal));
    EXPECT_EQ(img.at(0, 0), tiny::theme.widget.get_bg(normal));
}

TEST(PanelTest, the_logo_takes_the_colors_of_a_new_variant_when_restyled)
{
    const IconFiles files({"start-here"});
    tiny::wm::SymbolicIcons icons(tiny::get_display(), root_window(),
                                  {files.dir()});
    tiny::wm::Panel panel;
    panel.set_icons(&icons);
    panel.realize(root_window(), 0, 0);
    panel.map_all();
    const ::Window main = child_at(panel.get_window(), 0, 0);
    const int side = tiny::wm::shell_theme.panel;
    const int width = side * 3 / 5 * 2;
    send(main, make_event(Expose));

    tiny::wm::shell_theme.set_variant(tiny::Variant::Light);
    panel.restyle();
    XSync(tiny::get_display(), False);
    const Image img(main, width, side);
    const auto normal = static_cast<uint8_t>(tiny::Style::State::Normal);
    // no Expose was sent: the restyle itself drew the icon in the new color
    EXPECT_EQ(img.at(width / 2, side / 2),
              tiny::wm::shell_theme.panel_widgets.get_fg(normal));
    EXPECT_EQ(img.at(0, 0), tiny::wm::shell_theme.panel_widgets.get_bg(normal));

    tiny::wm::shell_theme.set_variant(tiny::Variant::Dark);
}

TEST(PanelTest, the_menu_of_the_logo_starts_at_the_left_edge_of_the_screen)
{
    const IconFiles files({"start-here"});
    tiny::wm::SymbolicIcons icons(tiny::get_display(), root_window(),
                                  {files.dir()});
    const WidgetFont font;
    const ShellFonts shell_fonts;
    tiny::wm::Panel panel;
    panel.set_icons(&icons);
    panel.realize(root_window(), 0, 0);
    panel.map_all();
    const ::Window main = child_at(panel.get_window(), 0, 0);
    ASSERT_NE(main, 0u);

    send(main, make_event(EnterNotify));
    send(main, make_event(ButtonRelease));

    EXPECT_EQ(attributes_of(panel.menu_main).map_state, IsViewable);
    EXPECT_EQ(attributes_of(panel.menu_main).x, 0);
}

TEST(PanelTest, without_the_logo_file_the_button_shows_the_text)
{
    tiny::wm::SymbolicIcons icons(tiny::get_display(), root_window(),
                                  {"/nonexistent"});
    tiny::wm::Panel panel;
    panel.set_icons(&icons);

    panel.realize(root_window(), 0, 0);

    EXPECT_EQ(attributes_of(child_at(panel.get_window(), 0, 0)).width, 200);
}

// ---- the layout of the applets ----

namespace {

using tiny::wm::PanelGroup;

//! The right edge of an applet and the one that the panel ends at
int right_of(const tiny::Widget& widget)
{
    return attributes_of(widget).x + widget.get_width();
}

//! A panel on a monitor of the given width, shown
void show_panel(tiny::wm::Panel& panel, int width)
{
    panel.realize(root_window(), 0, 0);
    panel.place({0, 0, width, 600});
    panel.map_all();
}

} // namespace

TEST(PanelLayoutAppletTest, the_order_is_by_group_and_rank_not_by_adding)
{
    tiny::wm::Panel panel;
    show_panel(panel, 800);
    tiny::Label tray(20, 20);
    tiny::Label second(30, 20);
    tiny::Label first(40, 20);
    tiny::Label keyboard(50, 20);
    tiny::Label status(60, 20);

    panel.add_applet(&tray, PanelGroup::Tray);
    panel.add_applet(&second, PanelGroup::Plugins, 2);
    panel.add_applet(&first, PanelGroup::Plugins, 1);
    panel.add_applet(&keyboard, PanelGroup::Keyboard);
    panel.add_applet(&status, PanelGroup::Indicators, 7);

    EXPECT_EQ(right_of(status), 799);
    EXPECT_EQ(right_of(keyboard), attributes_of(status).x);
    EXPECT_EQ(right_of(first), attributes_of(keyboard).x);
    EXPECT_EQ(right_of(second), attributes_of(first).x);
    EXPECT_EQ(right_of(tray), attributes_of(second).x);
}

TEST(PanelLayoutAppletTest, the_clock_is_in_the_middle_left_or_right)
{
    tiny::wm::Panel panel;
    show_panel(panel, 800);
    tiny::Label clock(100, 20);
    panel.add_applet(&clock, PanelGroup::Clock);
    EXPECT_EQ(attributes_of(clock).x, 350);

    panel.set_clock_position(tiny::wm::ClockPosition::Right);
    EXPECT_EQ(right_of(clock), 799);

    panel.set_clock_position(tiny::wm::ClockPosition::Left);
    // after the logo, a text button without the icons of the tests
    EXPECT_EQ(attributes_of(clock).x, tiny::wm::shell_theme.panel_app_width);
}

TEST(PanelLayoutAppletTest, a_hidden_or_removed_applet_takes_no_place)
{
    tiny::wm::Panel panel;
    show_panel(panel, 800);
    tiny::Label first(40, 20);
    tiny::Label second(30, 20);
    panel.add_applet(&first);
    panel.add_applet(&second);

    panel.set_applet_shown(&first, false);

    EXPECT_EQ(attributes_of(first).map_state, IsUnmapped);
    EXPECT_EQ(right_of(second), 799);
    panel.map_all(); // it stays hidden
    EXPECT_EQ(attributes_of(first).map_state, IsUnmapped);

    panel.set_applet_shown(&first, true);
    EXPECT_EQ(attributes_of(first).map_state, IsViewable);
    EXPECT_EQ(right_of(second), attributes_of(first).x);

    panel.remove(&first);
    EXPECT_EQ(right_of(second), 799);
}

TEST(PanelLayoutAppletTest, what_has_no_room_is_behind_a_button)
{
    const ShellFonts shell_fonts;
    tiny::wm::Panel panel;
    // room for the status, the first plugin and the icon
    const int app = tiny::wm::shell_theme.panel_app_width;
    show_panel(panel, app + 320);
    tiny::Label status(100, 20);
    tiny::Label first(150, 20);
    tiny::Label second(150, 20);
    tiny::Label third(150, 20);
    tiny::Label icon(20, 20);
    panel.add_applet(&status, PanelGroup::Indicators);
    panel.add_applet(&first, PanelGroup::Plugins, 0, "Weather");
    EXPECT_FALSE(panel.get_overflow_button().get_realized());
    panel.add_applet(&second, PanelGroup::Plugins, 1, "Monitor");
    panel.add_applet(&third, PanelGroup::Plugins, 1, "Monitor");
    panel.add_applet(&icon, PanelGroup::Tray);

    EXPECT_EQ(attributes_of(status).map_state, IsViewable);
    EXPECT_EQ(attributes_of(first).map_state, IsViewable);
    EXPECT_EQ(attributes_of(second).map_state, IsUnmapped);
    EXPECT_EQ(attributes_of(third).map_state, IsUnmapped);
    EXPECT_EQ(attributes_of(icon).map_state, IsViewable); // the tray last
    const tiny::wm::OverflowButton& more = panel.get_overflow_button();
    EXPECT_EQ(attributes_of(more).map_state, IsViewable);
    EXPECT_EQ(right_of(more), attributes_of(icon).x);
    EXPECT_EQ(more.list.get_lines(), std::vector<std::string>{"Monitor"});

    panel.map_all(); // the ones without a place stay unmapped
    EXPECT_EQ(attributes_of(second).map_state, IsUnmapped);

    panel.place({0, 0, app + 140, 600}); // only the status and the button
    EXPECT_EQ(
            more.list.get_lines(),
            (std::vector<std::string>{"Weather", "Monitor", "Tray icons: 1"}));
    EXPECT_EQ(attributes_of(status).map_state, IsViewable);

    panel.place({0, 0, app + 800, 600}); // a wider monitor: all of them fit

    EXPECT_EQ(attributes_of(second).map_state, IsViewable);
    EXPECT_EQ(attributes_of(icon).map_state, IsViewable);
    EXPECT_EQ(attributes_of(more).map_state, IsUnmapped);
    panel.map_all();
    EXPECT_EQ(attributes_of(more).map_state, IsUnmapped);
}

TEST(PanelLayoutAppletTest, a_click_on_the_button_lists_what_is_left_out)
{
    const WidgetFont font;
    const ShellFonts shell_fonts;
    tiny::wm::Panel panel;
    const int width = tiny::wm::shell_theme.panel_app_width + 400;
    show_panel(panel, width);
    tiny::Label first(300, 20);
    tiny::Label second(300, 20);
    panel.add_applet(&first, PanelGroup::Plugins, 0, "Weather");
    panel.add_applet(&second, PanelGroup::Plugins, 1, "Monitor");
    const tiny::wm::OverflowButton& more = panel.get_overflow_button();

    XEvent e = make_event(ButtonRelease);
    e.xbutton.button = Button1;
    e.xbutton.x = 5;
    e.xbutton.x_root = attributes_of(more).x + 5;
    send(more.get_window(), make_event(EnterNotify));
    send(more.get_window(), e);

    const XWindowAttributes list = attributes_of(more.list);
    EXPECT_EQ(list.map_state, IsViewable);
    // the title and the line
    EXPECT_EQ(children_of(more.list.get_window()).size(), 2u);
    EXPECT_GE(list.x, 0);
    EXPECT_LE(list.x + list.width, width);

    panel.set_applet_shown(&second, false); // nothing is left out any more

    EXPECT_EQ(attributes_of(more.list).map_state, IsUnmapped);
    EXPECT_TRUE(children_of(more.list.get_window()).empty());
}

TEST(PanelLayoutAppletTest, an_applet_hears_that_it_has_no_place)
{
    tiny::wm::Panel panel;
    show_panel(panel, 800);
    tiny::Label label(40, 20);
    int told = 0;

    panel.add_applet(&label, PanelGroup::Plugins, 0, "a", [&told] { ++told; });
    EXPECT_TRUE(panel.has_place(&label));
    EXPECT_EQ(told, 0);

    panel.set_applet_shown(&label, false);

    EXPECT_FALSE(panel.has_place(&label));
    EXPECT_EQ(told, 1);
}

TEST(PanelLayoutAppletTest, the_list_of_the_button_can_be_closed)
{
    const ShellFonts shell_fonts;
    tiny::wm::Panel panel;
    show_panel(panel, tiny::wm::shell_theme.panel_app_width + 100);
    tiny::Label label(300, 20);
    panel.add_applet(&label, PanelGroup::Plugins, 0, "Weather");
    const tiny::wm::OverflowButton& more = panel.get_overflow_button();
    XEvent e = make_event(ButtonRelease);
    e.xbutton.button = Button1;
    send(more.get_window(), make_event(EnterNotify));
    send(more.get_window(), e);
    ASSERT_EQ(attributes_of(more.list).map_state, IsViewable);

    panel.restyle(); // the list too
    panel.close_overflow_list();

    EXPECT_EQ(attributes_of(more.list).map_state, IsUnmapped);
}
