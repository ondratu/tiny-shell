#include "demo_bus.h"

using namespace tiny::demo;

TEST(DemoSessionBusTest, it_connects_once_when_it_is_asked)
{
    int tries = 0;
    SessionBus session([&tries](std::string& why) {
        ++tries;
        why = "nowhere";
        return std::unique_ptr<tiny::dbus::Bus>();
    });
    EXPECT_EQ(tries, 0);
    std::string why;
    EXPECT_EQ(session.get(why), nullptr);
    EXPECT_EQ(session.get(why), nullptr);
    EXPECT_EQ(why, "no session bus: nowhere");
    EXPECT_EQ(tries, 1);
}

TEST(DemoSessionBusTest, a_connection_that_is_lost_is_told)
{
    tiny::Timers timers;
    FakeDaemon daemon;
    SessionBus session([&](std::string&) { return daemon.connect(timers); });
    std::string why;
    EXPECT_NE(session.get(why), nullptr);
    daemon.close();
    EXPECT_EQ(session.get(why), nullptr);
    EXPECT_EQ(why, "the connection to the session bus is lost");
}

TEST(DemoSessionBusTest, a_service_that_nobody_offers_is_unsupported)
{
    const auto call = tiny::dbus::Message::call("a.b", "/", "a.b", "C");
    const auto answer = [&call](const std::string& name) {
        return call_failed(tiny::dbus::Message::error_to(call, name, "text"),
                           "a.b");
    };
    EXPECT_EQ(answer("org.freedesktop.DBus.Error.ServiceUnknown").outcome,
              Outcome::Unsupported);
    EXPECT_EQ(answer("org.freedesktop.DBus.Error.NameHasNoOwner").outcome,
              Outcome::Unsupported);
    const Result other = answer("org.freedesktop.DBus.Error.Failed");
    EXPECT_EQ(other.outcome, Outcome::Fail);
    EXPECT_EQ(other.reason, "a.b: text");
}
