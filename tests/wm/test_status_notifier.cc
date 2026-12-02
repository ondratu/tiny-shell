#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "fake_item.h"
#include "wm/status_notifier.h"

using fake_item::item;
using fake_item::key;
using fake_item::watcher;
using fake_item::watcher_path;
using tiny::dbus::Message;
using tiny::dbus::Value;
using tiny::wm::StatusItem;
using tiny::wm::StatusNotifier;

namespace {

class StatusNotifierTest : public ::testing::Test {
  protected:
    StatusNotifierTest(): bus(daemon.connect(timers)) {}

    StatusNotifier& start()
    {
        notifier = std::make_unique<StatusNotifier>(*bus, 16);
        notifier->on_changed = [this](const StatusItem& changed) {
            changes.push_back(changed.key() + " " + changed.status);
        };
        notifier->on_removed = [this](const std::string& gone) {
            removed.push_back(gone);
        };
        notifier->on_refused = [this](const std::string& problem) {
            refused.push_back(problem);
        };
        daemon.pump();
        return *notifier;
    }

    //! A property of the watcher, as a program reads it
    Value property(const std::string& name)
    {
        const auto reply = daemon.call(
                ":1.20", watcher_path, "org.freedesktop.DBus.Properties", "Get",
                {Value::string(watcher), Value::string(name)});
        return reply ? reply->arg(0) : Value();
    }

    tiny::Timers timers;
    FakeDaemon daemon;
    fake_item::Program program{daemon};
    std::unique_ptr<tiny::dbus::Bus> bus;
    std::unique_ptr<StatusNotifier> notifier;
    std::vector<std::string> changes;
    std::vector<std::string> removed;
    std::vector<std::string> refused; //!< the problems, "" for another one
};

TEST_F(StatusNotifierTest,
       takes_the_name_of_the_watcher_and_says_there_is_a_host)
{
    const StatusNotifier& shell = start();
    EXPECT_TRUE(shell.active());
    EXPECT_EQ(daemon.sent_of("RequestName").at(0).arg(0).as_string(), watcher);
    EXPECT_EQ(daemon.sent_of("StatusNotifierHostRegistered").size(), 1u);
    EXPECT_TRUE(property("IsStatusNotifierHostRegistered").as_bool());
    EXPECT_EQ(property("ProtocolVersion").as_int(1), 0);
    EXPECT_TRUE(property("RegisteredStatusNotifierItems").items().empty());
}

TEST_F(StatusNotifierTest, another_watcher_is_left_alone)
{
    daemon.taken.insert(watcher);
    const StatusNotifier& shell = start();
    EXPECT_FALSE(shell.active());
    EXPECT_EQ(refused, std::vector<std::string>{""});
    EXPECT_TRUE(daemon.sent_of("StatusNotifierHostRegistered").empty());
}

TEST_F(StatusNotifierTest, a_name_that_can_not_be_asked_for_is_told_why)
{
    daemon.fail("RequestName", "org.freedesktop.DBus.Error.AccessDenied",
                "not for you");
    const StatusNotifier& shell = start();
    EXPECT_FALSE(shell.active());
    EXPECT_EQ(refused, std::vector<std::string>{"not for you"});
}

TEST_F(StatusNotifierTest, a_bus_that_goes_away_is_no_other_watcher)
{
    daemon.ignore("RequestName");
    start();
    daemon.close();
    EXPECT_TRUE(refused.empty());
}

TEST_F(StatusNotifierTest, the_name_is_given_back)
{
    start();
    notifier.reset();
    EXPECT_EQ(daemon.sent_of("ReleaseName").at(0).arg(0).as_string(), watcher);
    const auto gone =
            daemon.call(":1.20", watcher_path, watcher,
                        "RegisterStatusNotifierHost", {Value::string("x")});
    ASSERT_TRUE(gone);
    EXPECT_EQ(gone.value_or(Message()).error_name,
              tiny::dbus::error::unknown_object);
}

TEST_F(StatusNotifierTest, an_item_is_registered_and_its_properties_are_read)
{
    const StatusNotifier& shell = start();
    program.properties = {{"Id", Value::string("player")}};
    const Message reply = program.add(":1.20").value_or(Message());
    EXPECT_EQ(reply.type, Message::Type::Return);
    ASSERT_EQ(shell.items().size(), 1u);
    ASSERT_NE(shell.find(key), nullptr);
    EXPECT_EQ(shell.find(key)->id, "player");
    EXPECT_EQ(changes, std::vector<std::string>{std::string(key) + " Active"});
    EXPECT_EQ(daemon.sent_of("StatusNotifierItemRegistered")
                      .at(0)
                      .arg(0)
                      .as_string(),
              key);
    EXPECT_EQ(property("RegisteredStatusNotifierItems").at(0).as_string(), key);
    const Message asked = daemon.sent_of("GetAll").at(0);
    EXPECT_EQ(asked.destination, ":1.20");
    EXPECT_EQ(asked.arg(0).as_string(), item);
    EXPECT_TRUE(asked.no_auto_start);
}

TEST_F(StatusNotifierTest, an_item_is_registered_by_its_path)
{
    const StatusNotifier& shell = start();
    program.add("/org/ayatana/Item", ":1.31");
    EXPECT_NE(shell.find(":1.31/org/ayatana/Item"), nullptr);
}

TEST_F(StatusNotifierTest, what_is_no_item_is_refused)
{
    const StatusNotifier& shell = start();
    EXPECT_EQ(program.add("no name").value_or(Message()).error_name,
              tiny::dbus::error::invalid_args);
    EXPECT_TRUE(shell.items().empty());
}

TEST_F(StatusNotifierTest, only_so_many_items_are_taken)
{
    const StatusNotifier& shell = start();
    ::testing::internal::CaptureStderr();
    for (size_t i = 0; i <= StatusNotifier::max_items; ++i) {
        program.add("/item/" + std::to_string(i));
    }
    EXPECT_NE(::testing::internal::GetCapturedStderr().find("Too many"),
              std::string::npos);
    EXPECT_EQ(shell.items().size(), StatusNotifier::max_items);
}

TEST_F(StatusNotifierTest, an_item_follows_the_signals_of_its_program)
{
    const StatusNotifier& shell = start();
    program.add(":1.20");
    changes.clear();
    program.properties = {{"Title", Value::string("new")},
                          {"Status", Value::string("Active")}};
    program.signal("NewTitle");
    EXPECT_EQ(shell.find(key)->title, "new");
    EXPECT_EQ(changes.size(), 1u);
    // the status is taken from the signal at once
    program.properties = {{"Status", Value::string("Passive")}};
    program.signal("NewStatus", {Value::string("Passive")});
    EXPECT_EQ(changes.at(1), std::string(key) + " Passive");
    changes.clear();
    daemon.signal(":1.20", "/StatusNotifierItem",
                  "org.freedesktop.DBus.Properties", "PropertiesChanged");
    daemon.pump();
    EXPECT_EQ(changes.size(), 1u);
    changes.clear();
    program.signal("NewTitle", {}, ":1.99"); // somebody else
    EXPECT_TRUE(changes.empty());
}

TEST_F(StatusNotifierTest,
       changes_while_the_properties_come_are_asked_once_more)
{
    start();
    program.add(":1.20");
    daemon.ignore("GetAll");
    const size_t before = daemon.sent_of("GetAll").size();
    for (int i = 0; i < 5; ++i) {
        program.signal("NewIcon");
    }
    ASSERT_EQ(daemon.sent_of("GetAll").size(), before + 1);
    daemon.deliver(Message::reply_to(daemon.sent_of("GetAll").back(),
                                     {Value::dictionary({})}));
    daemon.pump();
    EXPECT_EQ(daemon.sent_of("GetAll").size(), before + 2);
}

TEST_F(StatusNotifierTest, an_item_without_properties_is_not_ready)
{
    const StatusNotifier& shell = start();
    daemon.fail("GetAll", tiny::dbus::error::unknown_method);
    program.add(":1.20");
    ASSERT_NE(shell.find(key), nullptr);
    EXPECT_FALSE(shell.find(key)->ready);
    program.signal("NewStatus", {Value::string("Active")});
    EXPECT_TRUE(changes.empty());
}

TEST_F(StatusNotifierTest, registering_again_reads_the_item_again)
{
    const StatusNotifier& shell = start();
    program.add(":1.20");
    program.properties = {{"Title", Value::string("again")}};
    program.add(":1.20");
    EXPECT_EQ(shell.items().size(), 1u);
    EXPECT_EQ(shell.find(key)->title, "again");
}

TEST_F(StatusNotifierTest, an_item_goes_with_its_program)
{
    const StatusNotifier& shell = start();
    program.add(":1.20");
    daemon.set_owner(":1.20", "");
    daemon.pump();
    EXPECT_TRUE(shell.items().empty());
    EXPECT_EQ(removed, std::vector<std::string>{key});
    EXPECT_EQ(daemon.sent_of("StatusNotifierItemUnregistered")
                      .at(0)
                      .arg(0)
                      .as_string(),
              key);
}

TEST_F(StatusNotifierTest, a_program_that_is_gone_already_is_not_kept)
{
    const StatusNotifier& shell = start();
    daemon.fail("GetNameOwner", "org.freedesktop.DBus.Error.NameHasNoOwner");
    program.add("org.kde.StatusNotifierItem-1-1");
    EXPECT_TRUE(shell.items().empty());
}

TEST_F(StatusNotifierTest, the_items_go_with_the_bus)
{
    const StatusNotifier& shell = start();
    program.add(":1.20");
    daemon.close();
    EXPECT_TRUE(shell.items().empty());
}

TEST_F(StatusNotifierTest, the_watcher_answers_what_a_program_asks)
{
    start();
    program.add(":1.20");
    const auto ask = [this](const std::string& interface,
                            const std::string& member,
                            std::vector<Value> args = {}) {
        return daemon
                .call(":1.20", watcher_path, interface, member, std::move(args))
                .value_or(Message());
    };
    const Message all = ask("org.freedesktop.DBus.Properties", "GetAll",
                            {Value::string(watcher)});
    EXPECT_EQ(all.arg(0).lookup("ProtocolVersion").as_int(1), 0);
    EXPECT_EQ(all.arg(0)
                      .lookup("RegisteredStatusNotifierItems")
                      .at(0)
                      .as_string(),
              key);
    EXPECT_NE(ask("org.freedesktop.DBus.Introspectable", "Introspect")
                      .arg(0)
                      .as_string()
                      .find("RegisterStatusNotifierItem"),
              std::string::npos);
    EXPECT_EQ(ask("org.freedesktop.DBus.Properties", "Get",
                  {Value::string(watcher), Value::string("Nonsense")})
                      .error_name,
              tiny::dbus::error::invalid_args);
    EXPECT_EQ(ask("org.freedesktop.DBus.Properties", "GetAll",
                  {Value::string("other")})
                      .error_name,
              tiny::dbus::error::invalid_args);
    EXPECT_EQ(ask(watcher, "Nonsense").error_name,
              tiny::dbus::error::unknown_method);
    EXPECT_EQ(ask("org.other", "RegisterStatusNotifierItem").error_name,
              tiny::dbus::error::unknown_method);
    const size_t hosts = daemon.sent_of("StatusNotifierHostRegistered").size();
    EXPECT_EQ(ask(watcher, "RegisterStatusNotifierHost").type,
              Message::Type::Return);
    EXPECT_EQ(daemon.sent_of("StatusNotifierHostRegistered").size(), hosts + 1);
}

TEST_F(StatusNotifierTest, the_clicks_go_to_the_item)
{
    StatusNotifier& shell = start();
    program.add(":1.20");
    int unsupported = 0;
    const auto none = [&unsupported] { ++unsupported; };
    daemon.answer("Activate", {});
    shell.activate(key, 3, 4, none);
    shell.secondary_activate(key, 5, 6);
    shell.context_menu(key, 7, 8);
    shell.scroll(key, -120, false);
    shell.scroll(key, 120, true);
    daemon.pump();
    EXPECT_EQ(unsupported, 0);
    const Message activated = daemon.sent_of("Activate").at(0);
    EXPECT_EQ(activated.destination, ":1.20");
    EXPECT_EQ(activated.path, "/StatusNotifierItem");
    EXPECT_EQ(activated.arg(0).as_int(), 3);
    EXPECT_EQ(activated.arg(1).as_int(), 4);
    EXPECT_EQ(daemon.sent_of("SecondaryActivate").at(0).arg(0).as_int(), 5);
    EXPECT_EQ(daemon.sent_of("ContextMenu").at(0).arg(1).as_int(), 8);
    EXPECT_EQ(daemon.sent_of("Scroll").at(0).arg(0).as_int(), -120);
    EXPECT_EQ(daemon.sent_of("Scroll").at(0).arg(1).as_string(), "vertical");
    EXPECT_EQ(daemon.sent_of("Scroll").at(1).arg(1).as_string(), "horizontal");
    daemon.fail("Activate", tiny::dbus::error::unknown_method);
    shell.activate(key, 0, 0, none);
    daemon.pump();
    EXPECT_EQ(unsupported, 1);
    daemon.fail("Activate", tiny::dbus::error::no_reply);
    shell.activate(key, 0, 0, none);
    daemon.pump();
    EXPECT_EQ(unsupported, 1); // it may be busy, that is no answer "no"
    const size_t sent = daemon.sent.size();
    shell.activate(":1.99/none", 0, 0, none);
    EXPECT_EQ(daemon.sent.size(), sent);
}

} // namespace
