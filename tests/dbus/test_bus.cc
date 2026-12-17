#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "dbus/bus.h"
#include "fake_bus.h"

using tiny::dbus::Bus;
using tiny::dbus::Message;
using tiny::dbus::Scope;
using tiny::dbus::Value;
using namespace std::chrono_literals;

namespace {

class DbusBusTest : public ::testing::Test {
  protected:
    DbusBusTest(): bus(daemon.connect(timers)) { daemon.pump(); }

    static Message ask(const char* member = "Ask")
    {
        return Message::call("a.service", "/a", "a.service", member);
    }

    //! The owners that a watch of `name` was told
    Bus::Id watch(const std::string& name)
    {
        return bus->watch_name(name, [this](const std::string& owner) {
            owners.push_back(owner);
        });
    }

    tiny::Timers timers;
    FakeDaemon daemon;
    std::unique_ptr<Bus> bus;
    std::vector<std::string> owners;
};

TEST_F(DbusBusTest, says_hello_and_learns_its_name)
{
    ASSERT_FALSE(daemon.sent.empty());
    EXPECT_EQ(daemon.sent[0].member, "Hello");
    EXPECT_TRUE(bus->connected());
    EXPECT_EQ(bus->unique_name(), FakeDaemon::own_name);
}

TEST(DbusBusLifeTest, a_bus_that_refuses_hello_is_closed)
{
    tiny::Timers timers;
    FakeDaemon daemon;
    daemon.fail("Hello", "a.b.No");
    const auto bus = daemon.connect(timers);
    daemon.pump();
    EXPECT_FALSE(bus->connected());
    EXPECT_EQ(bus->call(Message::call("a.b", "/", "a.b", "X")), 0u);
}

TEST(DbusBusLifeTest, a_transport_that_sends_nothing_is_not_connected)
{
    tiny::Timers timers;
    FakeDaemon daemon;
    daemon.refuse = true;
    const auto bus = daemon.connect(timers);
    EXPECT_FALSE(bus->connected());
}

TEST_F(DbusBusTest, a_call_gets_its_reply_later)
{
    daemon.answer("Ask", {Value::int32(5)});
    long long got = 0;
    EXPECT_NE(bus->call(ask(),
                        [&](const Message& reply) {
                            got = reply.arg(0).as_int();
                        }),
              0u);
    EXPECT_EQ(got, 0);
    daemon.pump();
    EXPECT_EQ(got, 5);
}

TEST_F(DbusBusTest, a_call_without_a_function_asks_for_no_reply)
{
    EXPECT_NE(bus->call(ask()), 0u);
    EXPECT_TRUE(daemon.sent.back().no_reply);
    daemon.refuse = true;
    EXPECT_EQ(bus->call(ask()), 0u);
    EXPECT_FALSE(bus->send(ask()));
}

TEST_F(DbusBusTest, a_cancelled_call_hears_nothing)
{
    daemon.answer("Ask", {});
    int calls = 0;
    const Bus::Id id = bus->call(ask(), [&](const Message&) { ++calls; });
    bus->cancel(id);
    bus->cancel(id);
    daemon.pump();
    EXPECT_EQ(calls, 0);
}

TEST_F(DbusBusTest, a_call_without_an_answer_times_out)
{
    daemon.ignore("Ask");
    std::string error;
    bus->call(
            ask(), [&](const Message& reply) { error = reply.error_name; },
            1ms);
    daemon.pump();
    std::this_thread::sleep_for(5ms);
    daemon.pump();
    EXPECT_EQ(error, tiny::dbus::error::no_reply);
    // a reply that comes after it is dropped
    error.clear();
    daemon.deliver(Message::reply_to(daemon.sent.back()));
    EXPECT_EQ(error, "");
}

TEST_F(DbusBusTest, a_lost_connection_ends_the_calls_and_the_owners)
{
    daemon.owners["a.service"] = ":1.3";
    watch("a.service");
    daemon.pump();
    daemon.ignore("Ask");
    std::vector<std::string> errors;
    bus->call(ask(), [&](const Message& reply) {
        errors.push_back(reply.error_name);
        EXPECT_EQ(bus->call(ask(), [](const Message&) {}), 0u);
    });
    int closed = 0;
    bus->on_closed = [&] { ++closed; };
    daemon.close();
    daemon.close();
    EXPECT_FALSE(bus->connected());
    EXPECT_EQ(errors,
              std::vector<std::string>{tiny::dbus::error::disconnected});
    EXPECT_EQ(owners, (std::vector<std::string>{":1.3", ""}));
    EXPECT_EQ(closed, 1);
}

TEST_F(DbusBusTest, a_signal_goes_to_those_that_subscribed_it)
{
    std::vector<std::string> got;
    const Bus::Id id = bus->subscribe(
            {":1.3", "/a", "a.service", "Changed", ""},
            [&](const Message& signal) { got.push_back(signal.sender); });
    daemon.pump();
    ASSERT_EQ(daemon.sent_of("AddMatch").size(), 1u);
    daemon.signal(":1.3", "/a", "a.service", "Changed");
    daemon.signal(":1.4", "/a", "a.service", "Changed"); // not the sender
    daemon.signal(":1.3", "/b", "a.service", "Changed");
    EXPECT_EQ(got, std::vector<std::string>{":1.3"});
    bus->unsubscribe(id);
    bus->unsubscribe(id);
    daemon.signal(":1.3", "/a", "a.service", "Changed");
    EXPECT_EQ(got.size(), 1u);
    EXPECT_EQ(daemon.sent_of("RemoveMatch").size(), 1u);
}

TEST_F(DbusBusTest, a_subscription_without_a_sender_takes_any)
{
    int calls = 0;
    bus->subscribe({}, [&](const Message&) { ++calls; });
    daemon.signal(":1.9", "/a", "a.b", "C");
    EXPECT_EQ(calls, 1);
}

TEST_F(DbusBusTest, a_signal_of_a_name_is_believed_only_from_its_owner)
{
    int calls = 0;
    const Bus::Id id = bus->subscribe({"a.service", "", "a.service", "", ""},
                                      [&](const Message&) { ++calls; });
    daemon.signal(":1.3", "/a", "a.service", "Changed"); // owner not known
    daemon.pump();
    daemon.signal(":1.3", "/a", "a.service", "Changed"); // nobody owns it
    daemon.set_owner("a.service", ":1.3");
    daemon.signal(":1.3", "/a", "a.service", "Changed");
    daemon.signal(":1.4", "/a", "a.service", "Changed"); // somebody else
    daemon.signal("a.service", "/a", "a.service", "Changed");
    EXPECT_EQ(calls, 1);
    bus->unsubscribe(id);
    EXPECT_EQ(daemon.sent_of("RemoveMatch").size(), 2u); // the owner too
}

TEST_F(DbusBusTest, a_handler_may_unsubscribe_itself_and_others)
{
    int calls = 0;
    Bus::Id first = 0;
    Bus::Id second = 0;
    first = bus->subscribe({}, [&](const Message&) {
        ++calls;
        bus->unsubscribe(first);
        bus->unsubscribe(second);
    });
    second = bus->subscribe({}, [&](const Message&) { ++calls; });
    daemon.signal(":1.3", "/a", "a.b", "C");
    EXPECT_EQ(calls, 1);
}

TEST_F(DbusBusTest, a_watch_of_a_name_hears_the_owner_and_every_change)
{
    daemon.owners["a.service"] = ":1.3";
    const Bus::Id id = watch("a.service");
    daemon.pump();
    daemon.set_owner("a.service", "");
    daemon.set_owner("a.service", "");
    daemon.set_owner("a.service", ":1.5");
    EXPECT_EQ(owners, (std::vector<std::string>{":1.3", "", ":1.5"}));
    bus->unwatch_name(id);
    bus->unwatch_name(id);
    daemon.set_owner("a.service", ":1.6");
    EXPECT_EQ(owners.size(), 3u);
}

TEST_F(DbusBusTest, a_name_without_an_owner_is_told_too)
{
    watch("a.service");
    daemon.pump();
    EXPECT_EQ(owners, std::vector<std::string>{""});
}

TEST_F(DbusBusTest, a_second_watch_is_told_what_is_known)
{
    daemon.owners["a.service"] = ":1.3";
    watch("a.service");
    daemon.pump();
    const Bus::Id second = watch("a.service");
    EXPECT_EQ(owners.size(), 1u); // never from inside of the call
    daemon.pump();
    EXPECT_EQ(owners, (std::vector<std::string>{":1.3", ":1.3"}));
    watch("a.service");
    bus->unwatch_name(second);
    daemon.pump();
    EXPECT_EQ(owners.size(), 3u);
}

TEST_F(DbusBusTest, a_watch_that_ends_before_it_is_told_hears_nothing)
{
    daemon.owners["a.service"] = ":1.3";
    watch("a.service");
    daemon.pump();
    bus->unwatch_name(watch("a.service"));
    daemon.pump();
    EXPECT_EQ(owners.size(), 1u);
}

TEST_F(DbusBusTest, a_name_is_requested)
{
    std::vector<bool> got;
    const auto done = [&](bool owned) { got.push_back(owned); };
    bus->request_name("a.mine", done);
    daemon.pump();
    daemon.taken.insert("a.theirs");
    bus->request_name("a.theirs", done);
    daemon.pump();
    daemon.refuse = true;
    EXPECT_EQ(bus->request_name("a.mine", done), 0u);
    daemon.pump();
    EXPECT_EQ(got, (std::vector<bool>{true, false}));
    daemon.refuse = false;
    bus->release_name("a.mine");
    EXPECT_EQ(daemon.sent.back().member, "ReleaseName");
}

TEST_F(DbusBusTest, an_exported_object_answers_its_calls)
{
    bus->export_object("/me", [](const Message& call) {
        return Message::reply_to(call, {Value::string(call.member)});
    });
    const Message reply =
            daemon.call(":1.3", "/me", "a.b", "Do").value_or(Message());
    EXPECT_EQ(reply.destination, ":1.3");
    EXPECT_EQ(reply.arg(0).as_string(), "Do");
    EXPECT_TRUE(bus->has_object("/me"));
    EXPECT_FALSE(bus->has_object("/other"));
    bus->remove_object("/me");
    EXPECT_FALSE(bus->has_object("/me"));
    const Message gone =
            daemon.call(":1.3", "/me", "a.b", "Do").value_or(Message());
    EXPECT_EQ(gone.error_name, tiny::dbus::error::unknown_object);
}

TEST_F(DbusBusTest, an_exported_object_may_answer_later)
{
    Message waiting;
    bus->export_object("/me", [&waiting](const Message& call) {
        waiting = call; // the answer is sent when the user has chosen
        return Message();
    });
    const size_t before = daemon.sent.size();
    EXPECT_FALSE(daemon.call(":1.3", "/me", "a.b", "Ask").has_value());
    EXPECT_EQ(daemon.sent.size(), before);
    ASSERT_TRUE(
            bus->send(Message::reply_to(waiting, {Value::string("secret")})));
    ASSERT_EQ(daemon.sent.size(), before + 1);
    EXPECT_EQ(daemon.sent.back().type, Message::Type::Return);
    EXPECT_EQ(daemon.sent.back().destination, ":1.3");
    EXPECT_EQ(daemon.sent.back().reply_serial, waiting.serial);
}

TEST_F(DbusBusTest, a_call_that_wants_no_reply_gets_none)
{
    Message call = Message::call("", "/none", "a.b", "Do");
    call.sender = ":1.3";
    call.serial = 5;
    call.no_reply = true;
    const size_t before = daemon.sent.size();
    daemon.deliver(call);
    daemon.deliver(Message()); // nothing at all
    EXPECT_EQ(daemon.sent.size(), before);
}

TEST_F(DbusBusTest, a_scope_cancels_what_it_holds)
{
    int calls = 0;
    daemon.ignore("Ask");
    {
        Scope scope(*bus);
        EXPECT_EQ(&scope.get_bus(), bus.get());
        EXPECT_TRUE(scope.call(ask(), [&](const Message&) { ++calls; }));
        scope.subscribe({}, [&](const Message&) { ++calls; });
        scope.watch_name("a.service", [&](const std::string&) { ++calls; });
    }
    daemon.pump();
    daemon.deliver(Message::reply_to(daemon.sent_of("Ask").at(0)));
    daemon.signal(":1.3", "/a", "a.b", "C");
    daemon.set_owner("a.service", ":1.3");
    EXPECT_EQ(calls, 0);
}

TEST_F(DbusBusTest, a_reply_may_end_its_scope)
{
    daemon.answer("Ask", {});
    auto scope = std::make_unique<Scope>(*bus);
    int calls = 0;
    scope->call(ask(), [&](const Message&) {
        ++calls;
        scope.reset();
    });
    scope->call(ask(), nullptr);
    daemon.pump();
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(scope, nullptr);
}

TEST_F(DbusBusTest, a_scope_tells_a_call_that_can_not_be_sent)
{
    Scope scope(*bus);
    daemon.refuse = true;
    EXPECT_FALSE(scope.call(ask(), [](const Message&) {}));
}

TEST(DbusBusLifeTest, a_destroyed_bus_leaves_no_timer)
{
    tiny::Timers timers;
    FakeDaemon daemon;
    daemon.ignore("Ask");
    {
        const auto bus = daemon.connect(timers);
        daemon.pump();
        bus->call(Message::call("a.b", "/", "a.b", "Ask"),
                  [](const Message&) { FAIL(); });
        bus->watch_name("a.b", [](const std::string&) {});
        daemon.pump();
        bus->watch_name("a.b", [](const std::string&) { FAIL(); });
    }
    EXPECT_TRUE(timers.empty());
}

} // namespace
