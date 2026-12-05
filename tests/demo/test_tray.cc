#include "demo_bus.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "demo/tray.h"

using namespace std::chrono_literals;

namespace {

constexpr const char* watcher = "org.kde.StatusNotifierWatcher";
constexpr const char* item_interface = "org.kde.StatusNotifierItem";
constexpr const char* menu_interface = "com.canonical.dbusmenu";
constexpr const char* properties = "org.freedesktop.DBus.Properties";
constexpr const char* host_side = ":1.9";

class TrayTest : public DemoBusTest {
  protected:
    TrayTest()
    {
        daemon.owners[watcher] = ":1.2";
        daemon.on("Get", [this](const Message& call) {
            if (call.arg(0).as_string() != present) {
                return Message::error_to(
                        call, "org.freedesktop.DBus.Error.ServiceUnknown", "");
            }
            if (call.arg(1).as_string() == "IsStatusNotifierHostRegistered") {
                return Message::reply_to(
                        call, {Value::variant(Value::boolean(host))});
            }
            return Message::reply_to(call,
                                     {Value::variant(Value::strings(listed))});
        });
        own.on("RegisterStatusNotifierItem", [this](const Message& call) {
            if (takes) {
                listed = {call.arg(0).as_string() + "@/StatusNotifierItem"};
            }
            return Message::reply_to(call);
        });
        tray.add_commands(registry);
    }

    //! Serve both connections until nothing more happens
    void settle()
    {
        for (int i = 0; i < 6; ++i) {
            daemon.pump();
            own.pump();
        }
    }

    //! The result of a command, with the retries that it takes
    Result done(const std::string& command)
    {
        const size_t before = results.size();
        start(command);
        settle();
        for (int i = 0; i < 20 && results.size() == before; ++i) {
            timers.run_due(tiny::Timers::Clock::now() + 1s);
            settle();
        }
        if (results.size() == before) {
            ADD_FAILURE() << "no result: " << command;
            return Result::error("none");
        }
        return results.back();
    }

    //! The host removes the item from its list, then it is removed
    Result removed()
    {
        listed.clear();
        return done("tray remove");
    }

    Message ask(const std::string& path, const std::string& interface,
                const std::string& member, std::vector<Value> args = {})
    {
        const auto reply =
                own.call(host_side, path, interface, member, std::move(args));
        settle();
        if (!reply) {
            ADD_FAILURE() << "no reply: " << member;
            return {};
        }
        return *reply;
    }

    Message ask_menu(const std::string& member, std::vector<Value> args = {})
    {
        return ask("/MenuBar", menu_interface, member, std::move(args));
    }

    void click(int entry)
    {
        ask_menu("Event", {Value::int32(entry), Value::string("clicked"),
                           Value::variant(Value::int32(0)), Value::uint32(0)});
    }

    static Value numbers(const std::vector<int>& values)
    {
        std::vector<Value> rv;
        rv.reserve(values.size());
        for (const int one : values) {
            rv.push_back(Value::int32(one));
        }
        return Value::array("i", rv);
    }

    std::string present = watcher; //!< the watcher that there is
    bool host = true;
    bool takes = true; //!< the watcher lists what registers
    std::vector<std::string> listed;
    FakeDaemon own; //!< the connection of the item
    tiny::demo::Tray tray{session,
                          [this](std::string&) { return own.connect(timers); },
                          timers, emitter()};
};

} // namespace

TEST_F(TrayTest, the_item_is_registered_and_listed)
{
    const Result result = done("tray add");
    EXPECT_EQ(result.outcome, Outcome::Ok) << result.reason;
    EXPECT_TRUE(tray.has_sni());
    const Message asked = own.sent_of("RegisterStatusNotifierItem").back();
    EXPECT_EQ(asked.destination, watcher);
    EXPECT_EQ(asked.path, "/StatusNotifierWatcher");
    const std::string name = asked.arg(0).as_string();
    EXPECT_EQ(name.rfind("org.kde.StatusNotifierItem-", 0), 0u);
    EXPECT_EQ(own.sent_of("RequestName").back().arg(0).as_string(), name);
    EXPECT_EQ(done("tray add sni").outcome, Outcome::Fail);
    EXPECT_EQ(done("tray add kind=other").outcome, Outcome::Error);

    EXPECT_EQ(removed().outcome, Outcome::Ok);
    EXPECT_FALSE(tray.has_sni());
    EXPECT_EQ(done("tray remove").outcome, Outcome::Fail);
    EXPECT_TRUE(events.empty());                      // commands are no events
    EXPECT_EQ(done("tray add").outcome, Outcome::Ok); // and again
}

TEST_F(TrayTest, the_item_says_what_the_specification_asks_for)
{
    done("tray add");
    const Message all = ask("/StatusNotifierItem", properties, "GetAll",
                            {Value::string(item_interface)});
    const Value& given = all.arg(0);
    EXPECT_EQ(given.lookup("Category").as_string(), "ApplicationStatus");
    EXPECT_EQ(given.lookup("Id").as_string(), "tiny-demo");
    EXPECT_EQ(given.lookup("Status").as_string(), "Active");
    EXPECT_EQ(given.lookup("Menu").as_string(), "/MenuBar");
    EXPECT_EQ(given.lookup("IconPixmap").signature(), "a(iiay)");
    EXPECT_EQ(given.lookup("IconPixmap").at(0).at(2).as_bytes().size(),
              22u * 22u * 4u);
    EXPECT_EQ(given.lookup("ToolTip").signature(), "(sa(iiay)ss)");
    const Message one =
            ask("/StatusNotifierItem", properties, "Get",
                {Value::string(item_interface), Value::string("Title")});
    EXPECT_EQ(one.arg(0).as_string(), "Tiny Demo");
    EXPECT_EQ(ask("/StatusNotifierItem", properties, "Get",
                  {Value::string(item_interface), Value::string("Nothing")})
                      .type,
              Message::Type::Error);
    EXPECT_TRUE(ask("/StatusNotifierItem", properties, "GetAll",
                    {Value::string("other")})
                        .arg(0)
                        .items()
                        .empty());
    const Message xml =
            ask("/StatusNotifierItem", "org.freedesktop.DBus.Introspectable",
                "Introspect");
    EXPECT_NE(xml.arg(0).as_string().find("SecondaryActivate"),
              std::string::npos);
}

TEST_F(TrayTest, the_calls_of_a_host_become_events)
{
    done("tray add");
    for (const char* member :
         {"Activate", "SecondaryActivate", "ContextMenu"}) {
        EXPECT_EQ(ask("/StatusNotifierItem", item_interface, member,
                      {Value::int32(1), Value::int32(2)})
                          .type,
                  Message::Type::Return);
    }
    ask("/StatusNotifierItem", item_interface, "Scroll",
        {Value::int32(-1), Value::string("vertical")});
    ask("/StatusNotifierItem", item_interface, "ProvideXdgActivationToken",
        {Value::string("t")});
    EXPECT_EQ(ask("/StatusNotifierItem", item_interface, "Nothing").type,
              Message::Type::Error);
    ASSERT_EQ(events.size(), 4u);
    EXPECT_EQ(events[0], R"({"event":"tray.activated","data":)"
                         R"({"kind":"sni","how":"activate","x":1,"y":2}})");
    EXPECT_NE(events[1].find("secondary"), std::string::npos);
    EXPECT_NE(events[2].find("context"), std::string::npos);
    EXPECT_NE(events[3].find(R"("delta":-1,"orientation":"vertical")"),
              std::string::npos);
}

TEST_F(TrayTest, the_menu_has_its_layout)
{
    done("tray add");
    const Message layout =
            ask_menu("GetLayout",
                     {Value::int32(0), Value::int32(-1), Value::strings({})});
    const Value& root = layout.arg(1);
    EXPECT_EQ(root.signature(), "(ia{sv}av)");
    EXPECT_EQ(root.at(1).lookup("children-display").as_string(), "submenu");
    ASSERT_EQ(root.at(2).items().size(), 4u);
    const Value& second = root.at(2).at(1);
    EXPECT_EQ(second.at(1).lookup("type").as_string(), "separator");
    EXPECT_TRUE(ask_menu("GetLayout",
                         {Value::int32(0), Value::int32(0), Value::strings({})})
                        .arg(1)
                        .at(2)
                        .items()
                        .empty());
    EXPECT_EQ(ask_menu("GetLayout",
                       {Value::int32(9), Value::int32(-1), Value::strings({})})
                      .type,
              Message::Type::Error);

    const Message group = ask_menu(
            "GetGroupProperties", {numbers({1, 9}), Value::strings({"label"})});
    ASSERT_EQ(group.arg(0).items().size(), 1u);
    EXPECT_EQ(group.arg(0).at(0).at(1).lookup("label").as_string(),
              "Say hello");
    EXPECT_EQ(ask_menu("GetGroupProperties", {numbers({}), Value::strings({})})
                      .arg(0)
                      .items()
                      .size(),
              5u);
    EXPECT_EQ(ask_menu("GetProperty",
                       {Value::int32(3), Value::string("toggle-type")})
                      .arg(0)
                      .as_string(),
              "checkmark");
    EXPECT_EQ(
            ask_menu("GetProperty", {Value::int32(3), Value::string("nothing")})
                    .type,
            Message::Type::Error);
    EXPECT_FALSE(ask_menu("AboutToShow", {Value::int32(0)}).arg(0).as_bool());
    EXPECT_EQ(ask_menu("AboutToShowGroup", {numbers({0, 9})})
                      .arg(1)
                      .items()
                      .size(),
              1u);
    EXPECT_EQ(ask_menu("Event",
                       {Value::int32(9), Value::string("clicked"),
                        Value::variant(Value::int32(0)), Value::uint32(0)})
                      .type,
              Message::Type::Error);
    EXPECT_EQ(ask_menu("Nothing").type, Message::Type::Error);
    EXPECT_EQ(ask("/MenuBar", properties, "Get",
                  {Value::string(menu_interface), Value::string("Version")})
                      .arg(0)
                      .as_uint(),
              3u);
}

TEST_F(TrayTest, the_entries_of_the_menu_do_what_they_say)
{
    done("tray add");
    click(1);
    click(2); // the separator
    click(3);
    EXPECT_EQ(own.sent_of("LayoutUpdated").size(), 1u);
    EXPECT_EQ(own.sent_of("ItemsPropertiesUpdated").size(), 1u);
    EXPECT_EQ(ask_menu("GetProperty",
                       {Value::int32(3), Value::string("toggle-state")})
                      .arg(0)
                      .as_int(),
              1);
    ask_menu("Event", {Value::int32(1), Value::string("hovered"),
                       Value::variant(Value::int32(0)), Value::uint32(0)});
    const Value event = Value::structure(
            {Value::int32(4), Value::string("clicked"),
             Value::variant(Value::int32(0)), Value::uint32(0)});
    const Value unknown = Value::structure(
            {Value::int32(8), Value::string("clicked"),
             Value::variant(Value::int32(0)), Value::uint32(0)});
    EXPECT_EQ(ask_menu("EventGroup", {Value::array("(isvu)", {event, unknown})})
                      .arg(0)
                      .items()
                      .size(),
              1u);
    EXPECT_FALSE(tray.has_sni());
    EXPECT_EQ(
            events,
            (std::vector<std::string>{
                    R"({"event":"tray.menu","data":{"kind":"sni","item":"Say hello"}})",
                    R"({"event":"tray.menu","data":{"kind":"sni","item":"Checked","checked":true}})",
                    R"({"event":"tray.menu","data":{"kind":"sni","item":"Remove icon"}})",
                    R"({"event":"tray.removed","data":{"kind":"sni","by":"the menu"}})"}));
}

TEST_F(TrayTest, the_watcher_of_the_specification_is_asked_too)
{
    present = "org.freedesktop.StatusNotifierWatcher";
    daemon.owners[present] = ":1.3";
    EXPECT_EQ(done("tray add").outcome, Outcome::Ok);
    EXPECT_EQ(own.sent_of("RequestName")
                      .back()
                      .arg(0)
                      .as_string()
                      .rfind("org.freedesktop.StatusNotifierItem-", 0),
              0u);
}

TEST_F(TrayTest, without_a_watcher_or_a_host_it_is_unsupported)
{
    present = "none";
    EXPECT_EQ(done("tray add").outcome, Outcome::Unsupported);
    EXPECT_FALSE(tray.has_sni());
    present = watcher;
    host = false;
    EXPECT_EQ(done("tray add").outcome, Outcome::Unsupported);
    EXPECT_TRUE(tray.has_sni()); // it waits for a host
}

TEST_F(TrayTest, what_goes_wrong_is_told_and_leaves_no_icon)
{
    takes = false;
    EXPECT_EQ(done("tray add").reason, "the watcher does not list the item");
    EXPECT_FALSE(tray.has_sni());
    takes = true;
    own.fail("RegisterStatusNotifierItem", "org.freedesktop.DBus.Error.Failed");
    EXPECT_EQ(done("tray add").outcome, Outcome::Fail);
    own.fail("RequestName", "org.freedesktop.DBus.Error.Failed");
    EXPECT_EQ(done("tray add").outcome, Outcome::Fail);
    daemon.fail("Get", "org.freedesktop.DBus.Error.Failed");
    EXPECT_EQ(done("tray add").outcome, Outcome::Fail);
    daemon.refuse = true;
    EXPECT_EQ(done("tray add").outcome, Outcome::Fail);
    daemon.refuse = false;
    daemon.close();
    EXPECT_EQ(done("tray add").outcome, Outcome::Unsupported);
    EXPECT_EQ(done("tray remove").outcome, Outcome::Unsupported);
}

TEST_F(TrayTest, an_item_that_stays_listed_fails_to_be_removed)
{
    done("tray add");
    start("tray remove");
    EXPECT_EQ(done("tray add").outcome, Outcome::Fail); // still waiting
    for (int i = 0; i < 20; ++i) {
        timers.run_due(tiny::Timers::Clock::now() + 1s);
        settle();
    }
    EXPECT_EQ(results.back().reason, "the watcher still lists the item");
}

TEST_F(TrayTest, a_watcher_that_goes_away_takes_the_icon)
{
    done("tray add");
    daemon.set_owner(watcher, "");
    settle();
    EXPECT_FALSE(tray.has_sni());
    EXPECT_EQ(events, std::vector<std::string>{
                              R"({"event":"tray.removed","data":)"
                              R"({"kind":"sni","by":"the watcher is gone"}})"});
}

TEST_F(TrayTest, without_a_second_connection_there_is_no_icon)
{
    tiny::demo::Tray other{session,
                           [](std::string& why) {
                               why = "no more";
                               return std::unique_ptr<tiny::dbus::Bus>();
                           },
                           timers, emitter()};
    tiny::demo::Registry commands;
    other.add_commands(commands);
    std::optional<Result> result;
    commands.run("tray add",
                 [&result](const Result& given) { result = given; });
    settle();
    ASSERT_TRUE(result);
    EXPECT_EQ(result.value_or(Result::ok()).outcome, Outcome::Unsupported);
}

TEST_F(TrayTest, every_item_has_a_name_of_its_own)
{
    done("tray add");
    const std::string first =
            own.sent_of("RequestName").back().arg(0).as_string();
    removed();
    done("tray add");
    EXPECT_NE(own.sent_of("RequestName").back().arg(0).as_string(), first);
}

TEST_F(TrayTest, a_watcher_that_goes_while_the_item_is_added_fails_it)
{
    own.on("RegisterStatusNotifierItem", [this](const Message& call) {
        listed = {call.arg(0).as_string()};
        daemon.set_owner(watcher, "");
        return Message::reply_to(call);
    });
    EXPECT_EQ(done("tray add").reason,
              "the icon went while it was added: the watcher is gone");
    EXPECT_FALSE(tray.has_sni());
    // gone before anybody asks who it is
    EXPECT_EQ(done("tray add").outcome, Outcome::Fail);
    EXPECT_FALSE(tray.has_sni());
    EXPECT_TRUE(events.empty());
}

TEST_F(TrayTest, an_item_that_loses_its_connection_is_gone)
{
    done("tray add");
    own.close();
    settle();
    EXPECT_FALSE(tray.has_sni());
    EXPECT_EQ(events,
              std::vector<std::string>{
                      R"({"event":"tray.removed","data":{"kind":"sni",)"
                      R"("by":"the connection of the item is closed"}})"});
}

TEST_F(TrayTest, the_menu_works_while_the_item_waits_to_be_listed)
{
    takes = false;
    start("tray add");
    settle();
    click(3);
    timers.run_due();
    settle();
    ASSERT_EQ(events.size(), 1u);
    EXPECT_NE(events[0].find(R"("checked":true)"), std::string::npos);
    click(4);
    timers.run_due();
    settle();
    listed = {own.sent_of("RequestName").back().arg(0).as_string()};
    for (int i = 0; i < 20 && results.empty(); ++i) {
        timers.run_due(tiny::Timers::Clock::now() + 1s);
        settle();
    }
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].reason, "the icon went while it was added: the menu");
    EXPECT_FALSE(tray.has_sni());
    EXPECT_EQ(events.size(), 2u); // the two clicks, the command tells the rest
}

TEST_F(TrayTest, a_closed_connection_does_not_stay_behind_in_the_timers)
{
    auto other = std::make_unique<tiny::demo::Tray>(
            session, [this](std::string&) { return own.connect(timers); },
            timers, emitter());
    tiny::demo::Registry commands;
    other->add_commands(commands);
    bool added = false;
    commands.run("tray add", [&added](const Result&) { added = true; });
    settle();
    ASSERT_TRUE(added);
    commands.run("tray remove", [](const Result&) {});
    // the program ends before the timers run again: the timers of the loop
    // outlive what the connection is served by
    other.reset();
    EXPECT_TRUE(timers.empty());
}
