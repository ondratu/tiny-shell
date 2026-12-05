#include "demo_bus.h"

#include "demo/notifications.h"

using namespace std::chrono_literals;

namespace {

constexpr const char* server = ":1.5";
constexpr const char* name = "org.freedesktop.Notifications";
constexpr const char* path = "/org/freedesktop/Notifications";

class NotificationsTest : public DemoBusTest {
  protected:
    NotificationsTest()
    {
        daemon.owners[name] = server;
        notifications.add_commands(registry);
        daemon.on("Notify", [this](const Message& call) {
            const auto replaces = static_cast<uint32_t>(call.arg(1).as_uint());
            return Message::reply_to(
                    call, {Value::uint32(replaces != 0 ? replaces : ++given)});
        });
        daemon.answer("CloseNotification", {});
    }

    void closed(uint32_t id, uint32_t reason, const char* sender = server)
    {
        daemon.signal(sender, path, name, "NotificationClosed",
                      {Value::uint32(id), Value::uint32(reason)});
        daemon.pump();
    }

    //! The call of `Notify` that was sent last
    Message sent() const { return daemon.sent_of("Notify").back(); }

    uint32_t given = 0;
    tiny::demo::Notifications notifications{session, timers, emitter()};
};

} // namespace

TEST_F(NotificationsTest, a_notification_is_sent_as_the_specification_says)
{
    const Result result = run("notify send Hello body=there");
    EXPECT_EQ(result.outcome, Outcome::Ok);
    EXPECT_EQ(result.data.dump(), R"({"id":1})");
    const Message call = sent();
    EXPECT_EQ(call.destination, name);
    EXPECT_EQ(call.path, path);
    EXPECT_EQ(call.interface, name);
    ASSERT_EQ(call.args.size(), 8u);
    std::string signature;
    for (const Value& arg : call.args) {
        signature += arg.signature();
    }
    EXPECT_EQ(signature, "susssasa{sv}i");
    EXPECT_EQ(call.arg(0).as_string(), "tiny-demo");
    EXPECT_EQ(call.arg(1).as_uint(), 0u);
    EXPECT_EQ(call.arg(3).as_string(), "Hello");
    EXPECT_EQ(call.arg(4).as_string(), "there");
    EXPECT_TRUE(call.arg(5).items().empty());
    EXPECT_TRUE(call.arg(6).items().empty());
    EXPECT_EQ(call.arg(7).as_int(), -1);
}

TEST_F(NotificationsTest, the_arguments_become_hints_and_actions)
{
    run("notify send summary=a app=x icon=mail urgency=critical "
        "category=im.received transient=1 timeout=0 actions=a:Yes,b:No");
    const Message call = sent();
    EXPECT_EQ(call.arg(0).as_string(), "x");
    EXPECT_EQ(call.arg(2).as_string(), "mail");
    ASSERT_EQ(call.arg(5).items().size(), 4u);
    EXPECT_EQ(call.arg(5).at(0).as_string(), "a");
    EXPECT_EQ(call.arg(5).at(3).as_string(), "No");
    EXPECT_EQ(call.arg(6).lookup("urgency").type(), 'y');
    EXPECT_EQ(call.arg(6).lookup("urgency").as_uint(), 2u);
    EXPECT_EQ(call.arg(6).lookup("category").as_string(), "im.received");
    EXPECT_TRUE(call.arg(6).lookup("transient").as_bool());
    EXPECT_EQ(call.arg(7).as_int(), 0);
    for (const char* urgency : {"low", "normal"}) {
        run(std::string("notify send a urgency=") + urgency);
    }
    EXPECT_EQ(sent().arg(6).lookup("urgency").as_uint(), 1u);
}

TEST_F(NotificationsTest, wrong_arguments_are_refused)
{
    for (const char* wrong :
         {"urgency=high", "timeout=-2", "timeout=x", "actions=a", "actions=:b",
          "replace=0", "replace=x", "transient=maybe"}) {
        const Result result = run(std::string("notify send a ") + wrong);
        EXPECT_EQ(result.outcome, Outcome::Error) << wrong;
    }
    EXPECT_EQ(run("notify close x").outcome, Outcome::Error);
    EXPECT_TRUE(daemon.sent_of("Notify").empty());
}

TEST_F(NotificationsTest, a_notification_is_replaced_and_keeps_its_id)
{
    EXPECT_EQ(run("notify send a replace=last").outcome, Outcome::Fail);
    run("notify send a");
    EXPECT_EQ(run("notify send b replace=last").data.dump(), R"({"id":1})");
    EXPECT_EQ(sent().arg(1).as_uint(), 1u);
    EXPECT_EQ(run("notify send c replace=7").data.dump(), R"({"id":7})");
}

TEST_F(NotificationsTest, a_server_that_gives_a_wrong_id_fails)
{
    daemon.answer("Notify", {Value::uint32(0)});
    EXPECT_EQ(run("notify send a").outcome, Outcome::Fail);
    daemon.answer("Notify", {Value::uint32(4)});
    EXPECT_EQ(run("notify send a replace=3").outcome, Outcome::Fail);
}

TEST_F(NotificationsTest, the_new_id_of_a_wrong_replacement_is_followed)
{
    run("notify send a");
    daemon.answer("Notify", {Value::uint32(8)});
    EXPECT_EQ(run("notify send b replace=last").outcome, Outcome::Fail);
    start("notify close");
    EXPECT_EQ(daemon.sent_of("CloseNotification").back().arg(0).as_uint(), 8u);
    closed(8, 3);
    EXPECT_EQ(results.back().outcome, Outcome::Ok);
}

TEST_F(NotificationsTest, a_signal_before_the_id_is_known_is_not_lost)
{
    daemon.on("Notify", [this](const Message& call) {
        for (const uint32_t id : {4u, 5u}) { // only 5 will be ours
            daemon.signal(server, path, name, "NotificationClosed",
                          {Value::uint32(id), Value::uint32(1)});
        }
        return Message::reply_to(call, {Value::uint32(5)});
    });
    run("notify send a");
    EXPECT_EQ(events, std::vector<std::string>{
                              R"({"event":"notification.closed","data":)"
                              R"({"id":5,"reason":1,"why":"expired"}})"});
}

TEST_F(NotificationsTest, another_server_means_other_notifications)
{
    run("notify send a");
    start("notify close");
    daemon.set_owner(name, ":1.6");
    daemon.pump();
    ASSERT_EQ(results.size(), 2u);
    EXPECT_EQ(results.back().reason, "the notification server is gone");
    daemon.signal(":1.6", path, name, "ActionInvoked",
                  {Value::uint32(1), Value::string("of another")});
    daemon.pump();
    EXPECT_TRUE(events.empty());
    EXPECT_EQ(run("notify close").outcome, Outcome::Fail); // no last one
}

TEST_F(NotificationsTest, an_id_that_was_only_asked_to_close_is_not_followed)
{
    daemon.fail("CloseNotification", "org.freedesktop.DBus.Error.Failed");
    EXPECT_EQ(run("notify close 9").outcome, Outcome::Fail);
    daemon.signal(server, path, name, "ActionInvoked",
                  {Value::uint32(9), Value::string("of another")});
    daemon.pump();
    EXPECT_TRUE(events.empty());
}

TEST_F(NotificationsTest, an_id_is_any_number_of_32_bits)
{
    daemon.fail("CloseNotification", "org.freedesktop.DBus.Error.Failed");
    EXPECT_EQ(run("notify close 4294967295").outcome, Outcome::Fail);
    EXPECT_EQ(daemon.sent_of("CloseNotification").back().arg(0).as_uint(),
              4294967295u);
    for (const char* wrong : {"0", "4294967296", "-1", "x", "99999999999"}) {
        EXPECT_EQ(run(std::string("notify close id=") + wrong).outcome,
                  Outcome::Error)
                << wrong;
    }
}

TEST_F(NotificationsTest, without_a_server_it_is_unsupported)
{
    for (const char* member :
         {"Notify", "CloseNotification", "GetCapabilities"}) {
        daemon.fail(member, "org.freedesktop.DBus.Error.ServiceUnknown");
    }
    EXPECT_EQ(run("notify send a").outcome, Outcome::Unsupported);
    EXPECT_EQ(run("notify close 3").outcome, Outcome::Unsupported);
    EXPECT_EQ(run("notify caps").outcome, Outcome::Unsupported);
}

TEST_F(NotificationsTest, closing_waits_for_the_signal)
{
    run("notify send a");
    start("notify close");
    EXPECT_EQ(daemon.sent_of("CloseNotification").back().arg(0).as_uint(), 1u);
    EXPECT_TRUE(results.size() == 1);
    EXPECT_EQ(run("notify close 1").outcome, Outcome::Fail); // one at a time
    closed(1, 3);
    ASSERT_EQ(results.size(), 3u);
    EXPECT_EQ(results.back().outcome, Outcome::Ok);
    EXPECT_EQ(events.back(), R"({"event":"notification.closed","data":)"
                             R"({"id":1,"reason":3,"why":"closed"}})");
    later(10s); // the timer is gone
    EXPECT_EQ(results.size(), 3u);
}

TEST_F(NotificationsTest, the_signal_may_come_before_the_reply)
{
    daemon.on("CloseNotification", [this](const Message& call) {
        daemon.signal(server, path, name, "NotificationClosed",
                      {call.arg(0), Value::uint32(3)});
        return Message::reply_to(call);
    });
    run("notify send a");
    EXPECT_EQ(run("notify close last").outcome, Outcome::Ok);
}

TEST_F(NotificationsTest, closing_fails_without_the_right_signal)
{
    EXPECT_EQ(run("notify close").outcome, Outcome::Fail); // nothing sent
    start("notify close 9");
    later(tiny::demo::Notifications::closing + 1s);
    ASSERT_EQ(results.size(), 2u);
    EXPECT_EQ(results.back().reason, "no NotificationClosed came");
    start("notify close 9");
    closed(9, 2);
    ASSERT_EQ(results.size(), 3u);
    EXPECT_EQ(results.back().outcome, Outcome::Fail);
    daemon.fail("CloseNotification", "org.freedesktop.DBus.Error.Failed", "");
    EXPECT_EQ(run("notify close 9").outcome, Outcome::Fail);
}

TEST_F(NotificationsTest, the_signals_of_own_notifications_become_events)
{
    run("notify send a");
    daemon.signal(server, path, name, "ActivationToken",
                  {Value::uint32(1), Value::string("t")});
    daemon.signal(server, path, name, "ActionInvoked",
                  {Value::uint32(1), Value::string("yes")});
    daemon.signal(server, path, name, "ActionInvoked",
                  {Value::uint32(2), Value::string("of another")});
    daemon.signal(server, path, name, "Something", {Value::uint32(1)});
    closed(1, 1, ":1.99"); // not from the server
    closed(1, 1);
    closed(1, 2); // it is gone already
    EXPECT_EQ(
            events,
            (std::vector<std::string>{
                    R"({"event":"notification.token","data":{"id":1,"token":"t"}})",
                    R"({"event":"notification.action","data":{"id":1,"action":"yes"}})",
                    R"({"event":"notification.closed","data":{"id":1,"reason":1,"why":"expired"}})"}));
    run("notify send b");
    closed(2, 2);
    closed(2, 4);
    EXPECT_NE(events.back().find("dismissed"), std::string::npos);
    run("notify send c");
    closed(3, 4);
    EXPECT_NE(events.back().find("undefined"), std::string::npos);
}

TEST_F(NotificationsTest, the_server_says_what_it_can)
{
    daemon.answer("GetCapabilities", {Value::strings({"body", "actions"})});
    daemon.answer("GetServerInformation",
                  {Value::string("n"), Value::string("v"), Value::string("1"),
                   Value::string("1.2")});
    const Result result = run("notify caps");
    EXPECT_EQ(result.outcome, Outcome::Ok);
    EXPECT_EQ(result.data.dump(),
              R"({"capabilities":["body","actions"],"name":"n",)"
              R"("vendor":"v","version":"1","spec_version":"1.2"})");
    daemon.fail("GetServerInformation", "org.freedesktop.DBus.Error.Failed");
    EXPECT_EQ(run("notify caps").outcome, Outcome::Fail);
}

TEST_F(NotificationsTest, a_connection_that_sends_nothing_is_told)
{
    run("notify send a"); // connected and subscribed
    daemon.refuse = true;
    EXPECT_EQ(run("notify send a").outcome, Outcome::Error);
    EXPECT_EQ(run("notify close 1").outcome, Outcome::Fail);
    EXPECT_EQ(run("notify caps").outcome, Outcome::Fail);
    daemon.refuse = false;
    daemon.close();
    EXPECT_EQ(run("notify send a").outcome, Outcome::Unsupported);
    EXPECT_EQ(run("notify close 1").outcome, Outcome::Unsupported);
    EXPECT_EQ(run("notify caps").outcome, Outcome::Unsupported);
}
