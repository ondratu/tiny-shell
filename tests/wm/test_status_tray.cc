#include "wm_helpers.h"
#include "wm/shell_theme.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "fake_item.h"
#include "wm/panel.h"
#include "wm/status_tray.h"

using fake_item::entry;
using fake_item::key;
using fake_item::labelled;
using fake_item::pixmap;
using fake_item::pixmaps;
using tiny::dbus::Value;
using tiny::wm::StatusIcon;
using tiny::wm::StatusTray;

namespace {

class StatusTrayTest : public ::testing::Test {
  protected:
    StatusTrayTest():
        symbols(tiny::get_display(), root_window(), {}),
        bus(daemon.connect(timers))
    {
        panel.realize(root_window());
        panel.map_all();
        notifier = std::make_unique<tiny::wm::StatusNotifier>(*bus, 16);
        daemon.pump();
        program.properties = {
                {"IconPixmap", pixmaps({pixmap(16, 16, 0xffff0000)})},
                {"Menu", Value::object_path("/menu")}};
        program.rows = {labelled(1, "Open"),
                        entry(2, {{"label", Value::string("More")}},
                              {labelled(3, "Deep")})};
    }

    StatusTray& start()
    {
        tray = std::make_unique<StatusTray>(
                panel, root_window(), *notifier, symbols, timers, [this] {
                    ++themes;
                    return std::make_unique<tiny::xdg::IconTheme>(
                            std::vector<std::string>{},
                            std::vector<std::string>{});
                });
        tray->set_screen({0, 0, 800, 600});
        return *tray;
    }

    //! A click on the icon of the item, as the server tells it
    void click(unsigned button)
    {
        StatusIcon* icon = tray->find(key);
        ASSERT_NE(icon, nullptr);
        XEvent e = make_event(button > Button3 ? ButtonPress : ButtonRelease);
        e.xbutton.button = button;
        e.xbutton.x = 2;
        e.xbutton.y = 2;
        e.xbutton.x_root = 100;
        e.xbutton.y_root = 5;
        e.xbutton.time = 55;
        send(icon->get_window(), e);
        daemon.pump();
    }

    //! A click on a row of the menu
    void choose(size_t index)
    {
        const tiny::wm::TrayMenuItem& row = tray->get_menu().item(index);
        send(row.get_window(), make_event(EnterNotify));
        XEvent release = make_event(ButtonRelease);
        release.xbutton.button = Button1;
        release.xbutton.time = 99;
        send(row.get_window(), release);
        daemon.pump();
    }

    bool menu_shown()
    {
        XSync(tiny::get_display(), False);
        return attributes_of(tray->get_menu()).map_state == IsViewable;
    }

    std::vector<std::string> rows()
    {
        std::vector<std::string> rv;
        rv.reserve(tray->get_menu().size());
        for (size_t i = 0; i < tray->get_menu().size(); ++i) {
            rv.push_back(tray->get_menu().item(i).get_row().text);
        }
        return rv;
    }

    const ShellFonts fonts;
    tiny::wm::Panel panel;
    tiny::wm::SymbolicIcons symbols;
    tiny::Timers timers;
    FakeDaemon daemon;
    fake_item::Program program{daemon};
    std::unique_ptr<tiny::dbus::Bus> bus;
    std::unique_ptr<tiny::wm::StatusNotifier> notifier;
    std::unique_ptr<StatusTray> tray;
    int themes = 0; //!< the icon themes that were made
};

TEST_F(StatusTrayTest, an_item_has_an_icon_in_the_panel)
{
    start();
    EXPECT_EQ(themes, 0); // not before there is an icon
    program.add(":1.20");
    ASSERT_EQ(tray->size(), 1u);
    EXPECT_EQ(themes, 1);
    StatusIcon* icon = tray->find(key);
    ASSERT_NE(icon, nullptr);
    EXPECT_TRUE(icon->has_picture());
    EXPECT_EQ(attributes_of(*icon).map_state, IsViewable);
    EXPECT_EQ(icon->get_parent_window(), panel.get_window());
    send(icon->get_window(), make_event(Expose));
    send(icon->get_window(), make_event(EnterNotify));
    send(icon->get_window(), make_event(LeaveNotify));
    tray->restyle();
    EXPECT_TRUE(tray->find(key)->has_picture());
}

TEST_F(StatusTrayTest, the_items_that_are_there_already_are_shown)
{
    program.add(":1.20");
    EXPECT_EQ(start().size(), 1u);
}

TEST_F(StatusTrayTest, a_passive_item_is_not_shown)
{
    start();
    program.add(":1.20");
    program.properties = {{"Status", Value::string("Passive")}};
    program.signal("NewStatus", {Value::string("Passive")});
    EXPECT_EQ(tray->size(), 0u);
    program.properties = {{"Status", Value::string("Active")}};
    program.signal("NewStatus", {Value::string("Active")});
    EXPECT_EQ(tray->size(), 1u);
}

TEST_F(StatusTrayTest, the_icon_goes_with_the_program_and_with_the_tray)
{
    start();
    program.add(":1.20");
    daemon.set_owner(":1.20", "");
    daemon.pump();
    EXPECT_EQ(tray->size(), 0u);
    EXPECT_EQ(tray->find(key), nullptr);
    daemon.owners.erase(":1.20");
    daemon.set_owner(":1.20", ":1.20");
    program.add(":1.20");
    tray.reset();
    XSync(tiny::get_display(), False);
    EXPECT_EQ(children_of(panel.get_window()).size(), 1u); // the logo
    program.signal("NewIcon"); // nobody listens, nothing happens
}

TEST_F(StatusTrayTest, the_clicks_are_told_to_the_item)
{
    start();
    program.add(":1.20");
    daemon.answer("Activate", {});
    click(Button1);
    click(Button2);
    click(Button4);
    click(Button5);
    click(6);
    click(7);
    EXPECT_EQ(daemon.sent_of("Activate").at(0).arg(0).as_int(), 100);
    EXPECT_EQ(daemon.sent_of("SecondaryActivate").size(), 1u);
    const auto scrolls = daemon.sent_of("Scroll");
    ASSERT_EQ(scrolls.size(), 4u);
    EXPECT_EQ(scrolls[0].arg(0).as_int(), 120);
    EXPECT_EQ(scrolls[1].arg(0).as_int(), -120);
    EXPECT_EQ(scrolls[2].arg(1).as_string(), "horizontal");
    EXPECT_EQ(scrolls[3].arg(0).as_int(), -120);
    EXPECT_FALSE(menu_shown());
}

TEST_F(StatusTrayTest, a_release_outside_of_the_icon_is_no_click)
{
    start();
    program.add(":1.20");
    XEvent e = make_event(ButtonRelease);
    e.xbutton.button = Button1;
    e.xbutton.x = -5;
    send(tray->find(key)->get_window(), e);
    daemon.pump();
    EXPECT_TRUE(daemon.sent_of("Activate").empty());
}

TEST_F(StatusTrayTest, the_right_button_opens_the_menu_under_the_icon)
{
    start();
    program.add(":1.20");
    click(Button3);
    ASSERT_TRUE(menu_shown());
    EXPECT_EQ(rows(), (std::vector<std::string>{"Open", "More  ▸"}));
    EXPECT_EQ(attributes_of(tray->get_menu()).y, tiny::wm::shell_theme.panel);
}

TEST_F(StatusTrayTest, a_chosen_row_is_told_to_the_program)
{
    start();
    program.add(":1.20");
    click(Button3);
    choose(0);
    const auto events = daemon.sent_of("Event");
    bool clicked = false;
    for (const auto& event : events) {
        if (event.arg(1).as_string() == "clicked") {
            clicked = true;
            EXPECT_EQ(event.arg(0).as_int(), 1);
            EXPECT_EQ(event.arg(3).as_uint(), 99u);
        }
    }
    EXPECT_TRUE(clicked);
    EXPECT_FALSE(menu_shown());
}

TEST_F(StatusTrayTest, a_submenu_opens_and_closes_in_the_menu)
{
    start();
    program.add(":1.20");
    click(Button3);
    choose(1);
    EXPECT_TRUE(menu_shown());
    EXPECT_EQ(rows(), (std::vector<std::string>{"Open", "More  ▾", "Deep"}));
    EXPECT_EQ(daemon.sent_of("AboutToShow").back().arg(0).as_int(), 2);
    choose(1);
    EXPECT_EQ(rows().size(), 2u);
}

TEST_F(StatusTrayTest, a_menu_that_changes_changes_while_it_is_open)
{
    start();
    program.add(":1.20");
    click(Button3);
    program.rows = {labelled(1, "Other")};
    daemon.signal(":1.20", "/menu", fake_item::menu, "LayoutUpdated");
    daemon.pump();
    EXPECT_EQ(rows(), std::vector<std::string>{"Other"});
    program.rows = {}; // nothing left to show
    daemon.signal(":1.20", "/menu", fake_item::menu, "LayoutUpdated");
    daemon.pump();
    EXPECT_FALSE(menu_shown());
}

TEST_F(StatusTrayTest, a_closed_menu_forgets_the_program)
{
    start();
    program.add(":1.20");
    click(Button3);
    tray->get_menu().unmap();
    daemon.pump();
    EXPECT_EQ(daemon.sent_of("Event").back().arg(1).as_string(), "closed");
    const size_t asked = daemon.sent_of("GetLayout").size();
    daemon.signal(":1.20", "/menu", fake_item::menu, "LayoutUpdated");
    daemon.pump();
    EXPECT_EQ(daemon.sent_of("GetLayout").size(), asked);
}

TEST_F(StatusTrayTest, the_menu_of_an_item_that_goes_is_closed)
{
    start();
    program.add(":1.20");
    click(Button3);
    daemon.set_owner(":1.20", "");
    daemon.pump();
    EXPECT_FALSE(menu_shown());
}

TEST_F(StatusTrayTest, an_item_that_can_not_be_activated_shows_its_menu)
{
    start();
    program.add(":1.20");
    daemon.fail("Activate", tiny::dbus::error::unknown_method);
    click(Button1);
    EXPECT_TRUE(menu_shown());
}

TEST_F(StatusTrayTest, an_item_that_is_a_menu_opens_it_with_the_left_button)
{
    start();
    program.properties.emplace_back("ItemIsMenu", Value::boolean(true));
    program.add(":1.20");
    click(Button1);
    EXPECT_TRUE(menu_shown());
    EXPECT_TRUE(daemon.sent_of("Activate").empty());
}

TEST_F(StatusTrayTest, without_a_menu_the_program_is_asked_to_show_its_own)
{
    start();
    program.properties = {};
    program.add(":1.20");
    click(Button3);
    EXPECT_EQ(daemon.sent_of("ContextMenu").size(), 1u);
    daemon.fail("Activate", tiny::dbus::error::unknown_method);
    click(Button1);
    EXPECT_EQ(daemon.sent_of("ContextMenu").size(), 2u);
    EXPECT_FALSE(menu_shown());
}

TEST_F(StatusTrayTest, a_menu_that_can_not_be_read_is_left_to_the_program)
{
    start();
    program.add(":1.20");
    daemon.fail("GetLayout", tiny::dbus::error::unknown_object);
    click(Button3);
    EXPECT_EQ(daemon.sent_of("ContextMenu").size(), 1u);
    EXPECT_FALSE(menu_shown());
}

TEST_F(StatusTrayTest, a_menu_closed_before_it_came_does_not_open)
{
    start();
    program.add(":1.20");
    daemon.ignore("AboutToShow");
    click(Button3);
    tray->close_menu();
    daemon.deliver(tiny::dbus::Message::reply_to(
            daemon.sent_of("AboutToShow").back()));
    daemon.pump();
    EXPECT_FALSE(menu_shown());
}

TEST_F(StatusTrayTest, an_answer_after_the_tray_is_gone_is_dropped)
{
    start();
    program.add(":1.20");
    daemon.ignore("Activate");
    click(Button1);
    tray.reset();
    daemon.deliver(tiny::dbus::Message::error_to(
            daemon.sent_of("Activate").back(),
            tiny::dbus::error::unknown_method, "no"));
    daemon.pump();
    EXPECT_TRUE(daemon.sent_of("GetLayout").empty());
}

} // namespace
