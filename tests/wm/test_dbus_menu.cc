#include <gtest/gtest.h>

#include <memory>
#include <set>
#include <string>
#include <vector>

#include "fake_item.h"
#include "wm/dbus_menu.h"

using fake_item::entry;
using fake_item::labelled;
using tiny::dbus::Message;
using tiny::dbus::Value;
using tiny::wm::DbusMenu;
using tiny::wm::menu_label;
using tiny::wm::menu_rows;
using tiny::wm::MenuEntry;
using tiny::wm::MenuRow;
using tiny::wm::read_menu;

namespace {

Value flag(const char* name, bool value)
{
    return entry(
            9, {{name, Value::boolean(value)}, {"label", Value::string("x")}});
}

Value separator(int id = 50)
{
    return entry(id, {{"type", Value::string("separator")}});
}

Value toggle(int id, const char* type, int state)
{
    return entry(id, {{"label", Value::string("t")},
                      {"toggle-type", Value::string(type)},
                      {"toggle-state", Value::int32(state)}});
}

std::vector<std::string> texts(const std::vector<MenuRow>& rows)
{
    std::vector<std::string> rv;
    rv.reserve(rows.size());
    for (const MenuRow& row : rows) {
        rv.push_back(row.separator ? "-" : row.text);
    }
    return rv;
}

//! The menu with these entries
MenuEntry menu_of(const std::vector<Value>& entries)
{
    auto read = read_menu(entry(0, {}, entries));
    EXPECT_TRUE(read);
    return read ? std::move(*read) : MenuEntry();
}

std::vector<std::string> shown(const std::vector<Value>& entries,
                               const std::set<int>& open = {})
{
    return texts(menu_rows(menu_of(entries), open));
}

} // namespace

TEST(DbusMenuTest, the_marks_of_the_mnemonics_are_dropped)
{
    EXPECT_EQ(menu_label("_File"), "File");
    EXPECT_EQ(menu_label("a__b_c_"), "a_bc");
    EXPECT_EQ(menu_label("two\nlines"), "two lines");
}

TEST(DbusMenuTest, a_layout_is_read)
{
    const MenuEntry menu =
            menu_of({entry(1, {{"label", Value::string("_Open")},
                               {"enabled", Value::boolean(false)}}),
                     entry(2, {{"label", Value::string("More")}},
                           {labelled(3, "Deep")})});
    ASSERT_EQ(menu.children.size(), 2u);
    EXPECT_EQ(menu.children[0].label, "Open");
    EXPECT_FALSE(menu.children[0].enabled);
    EXPECT_FALSE(menu.children[0].submenu);
    EXPECT_TRUE(menu.children[1].submenu);
    EXPECT_EQ(menu.children[1].children.at(0).id, 3);
}

TEST(DbusMenuTest, what_is_no_layout_is_not_read)
{
    EXPECT_FALSE(read_menu(Value()));
    EXPECT_FALSE(read_menu(Value::string("x")));
    EXPECT_FALSE(read_menu(Value::structure({Value::int32(0)})));
    EXPECT_TRUE(menu_of({Value::int32(4)}).children.empty());
}

TEST(DbusMenuTest, a_menu_that_is_too_big_is_cut)
{
    std::vector<Value> many;
    many.reserve(700);
    for (int i = 0; i < 700; ++i) {
        many.push_back(labelled(i, "x"));
    }
    EXPECT_EQ(shown(many).size(), tiny::wm::max_menu_entries);
    Value deep = labelled(100, "bottom");
    for (int i = 0; i < 20; ++i) {
        deep = entry(i + 1, {{"label", Value::string("level")}}, {deep});
    }
    std::set<int> open;
    for (int i = 0; i <= 100; ++i) {
        open.insert(i);
    }
    EXPECT_EQ(shown({deep}, open).size(),
              static_cast<size_t>(tiny::wm::max_menu_depth));
}

TEST(DbusMenuTest, a_long_label_is_cut_between_its_characters)
{
    std::string label;
    for (int i = 0; i < 150; ++i) {
        label += "ž";
    }
    const std::vector<std::string> rows = shown({labelled(1, "a" + label)});
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_LT(rows[0].size(), 210u);
    EXPECT_EQ(rows[0].substr(rows[0].size() - 5), "ž…");
}

TEST(DbusMenuTest, what_is_invisible_and_needless_separators_are_left_out)
{
    EXPECT_EQ(shown({separator(), labelled(1, "a"), separator(), separator(),
                     flag("visible", false), separator(), labelled(2, "b"),
                     separator()}),
              (std::vector<std::string>{"a", "-", "b"}));
}

TEST(DbusMenuTest, the_toggles_are_marked)
{
    EXPECT_EQ(shown({toggle(1, "checkmark", 1), toggle(2, "checkmark", 0),
                     toggle(3, "radio", 1), toggle(4, "radio", -1)}),
              (std::vector<std::string>{"✓ t", "   t", "● t", "○ t"}));
}

TEST(DbusMenuTest, a_submenu_is_shown_under_its_entry_when_it_is_open)
{
    const std::vector<Value> menu = {
            entry(1, {{"label", Value::string("More")}}, {labelled(2, "Deep")}),
            labelled(3, "After"),
            entry(4,
                  {{"label", Value::string("Off")},
                   {"enabled", Value::boolean(false)},
                   {"children-display", Value::string("submenu")}},
                  {labelled(5, "Hidden")})};
    EXPECT_EQ(shown(menu),
              (std::vector<std::string>{"More  ▸", "After", "Off  ▸"}));
    EXPECT_EQ(shown(menu, {1, 4}),
              (std::vector<std::string>{"More  ▾", "Deep", "After", "Off  ▾"}));
    const auto rows = menu_rows(menu_of(menu), {1});
    EXPECT_EQ(rows.at(1).depth, 1);
    EXPECT_TRUE(rows.at(0).submenu);
    EXPECT_FALSE(rows.at(3).enabled);
}

namespace {

class DbusMenuClientTest : public ::testing::Test {
  protected:
    DbusMenuClientTest(): bus(daemon.connect(timers))
    {
        program.rows = {labelled(1, "Open")};
    }

    DbusMenu& open()
    {
        menu = std::make_unique<DbusMenu>(*bus, ":1.20", "/menu");
        menu->on_changed = [this] { ++changes; };
        menu->on_failed = [this] { ++failures; };
        menu->load();
        daemon.pump();
        return *menu;
    }

    //! The events that were sent, as "id what"
    std::vector<std::string> events() const
    {
        std::vector<std::string> rv;
        for (const Message& message : daemon.sent_of("Event")) {
            rv.push_back(std::to_string(message.arg(0).as_int()) + " " +
                         message.arg(1).as_string());
        }
        return rv;
    }

    tiny::Timers timers;
    FakeDaemon daemon;
    fake_item::Program program{daemon};
    std::unique_ptr<tiny::dbus::Bus> bus;
    std::unique_ptr<DbusMenu> menu;
    int changes = 0;
    int failures = 0;
};

TEST_F(DbusMenuClientTest, the_menu_is_asked_for_and_read)
{
    const DbusMenu& read = open();
    EXPECT_TRUE(read.loaded());
    ASSERT_EQ(read.root().children.size(), 1u);
    EXPECT_EQ(read.root().children[0].label, "Open");
    EXPECT_EQ(changes, 1);
    EXPECT_EQ(daemon.sent_of("AboutToShow").at(0).destination, ":1.20");
    EXPECT_EQ(daemon.sent_of("GetLayout").at(0).path, "/menu");
    EXPECT_EQ(events(), std::vector<std::string>{"0 opened"});
}

TEST_F(DbusMenuClientTest, a_program_without_about_to_show_has_a_menu_too)
{
    daemon.fail("AboutToShow", tiny::dbus::error::unknown_method);
    EXPECT_TRUE(open().loaded());
}

TEST_F(DbusMenuClientTest, a_click_and_the_end_are_told)
{
    open().click(1, 1234);
    EXPECT_EQ(daemon.sent_of("Event").back().arg(3).as_uint(), 1234u);
    menu.reset();
    EXPECT_EQ(events(),
              (std::vector<std::string>{"0 opened", "1 clicked", "0 closed"}));
}

TEST_F(DbusMenuClientTest, a_change_of_the_menu_is_read)
{
    open();
    program.rows = {labelled(1, "Open"), labelled(2, "Close")};
    daemon.signal(":1.20", "/menu", fake_item::menu, "LayoutUpdated");
    daemon.pump();
    EXPECT_EQ(menu->root().children.size(), 2u);
    daemon.signal(":1.20", "/menu", fake_item::menu, "ItemsPropertiesUpdated");
    daemon.pump();
    EXPECT_EQ(changes, 3);
}

TEST_F(DbusMenuClientTest, changes_while_it_is_read_are_read_once_more)
{
    open();
    daemon.ignore("GetLayout");
    const size_t before = daemon.sent_of("GetLayout").size();
    for (int i = 0; i < 4; ++i) {
        daemon.signal(":1.20", "/menu", fake_item::menu, "LayoutUpdated");
    }
    ASSERT_EQ(daemon.sent_of("GetLayout").size(), before + 1);
    daemon.deliver(Message::reply_to(daemon.sent_of("GetLayout").back(),
                                     {Value::uint32(2), entry(0, {})}));
    EXPECT_EQ(daemon.sent_of("GetLayout").size(), before + 2);
}

TEST_F(DbusMenuClientTest, a_submenu_that_the_program_fills_is_read_again)
{
    open();
    const size_t before = daemon.sent_of("GetLayout").size();
    menu->open_submenu(1);
    daemon.pump();
    EXPECT_EQ(daemon.sent_of("GetLayout").size(), before);
    daemon.answer("AboutToShow", {Value::boolean(true)});
    menu->open_submenu(1);
    daemon.pump();
    EXPECT_EQ(daemon.sent_of("GetLayout").size(), before + 1);
}

TEST_F(DbusMenuClientTest, a_menu_that_can_not_be_read_is_told)
{
    daemon.fail("GetLayout", tiny::dbus::error::unknown_object);
    EXPECT_FALSE(open().loaded());
    EXPECT_EQ(failures, 1);
    menu.reset();
    EXPECT_TRUE(events().empty()); // never opened
}

TEST_F(DbusMenuClientTest, a_menu_that_was_read_stays_when_it_fails_later)
{
    open();
    daemon.answer("GetLayout", {Value::uint32(3)});
    daemon.signal(":1.20", "/menu", fake_item::menu, "LayoutUpdated");
    daemon.pump();
    EXPECT_EQ(failures, 0);
    EXPECT_EQ(menu->root().children.size(), 1u);
}

TEST_F(DbusMenuClientTest, a_bus_that_takes_nothing_is_a_failure)
{
    daemon.refuse = true;
    open();
    EXPECT_EQ(failures, 1);
}

TEST_F(DbusMenuClientTest, a_function_may_destroy_the_menu)
{
    menu = std::make_unique<DbusMenu>(*bus, ":1.20", "/menu");
    menu->on_changed = [this] { menu.reset(); };
    menu->load();
    daemon.pump();
    EXPECT_EQ(menu, nullptr);
    daemon.refuse = true;
    menu = std::make_unique<DbusMenu>(*bus, ":1.20", "/menu");
    menu->on_failed = [this] { menu.reset(); };
    menu->load();
    EXPECT_EQ(menu, nullptr);
}

} // namespace
