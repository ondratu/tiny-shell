#include "demo_bus.h"

#include "demo/inhibit.h"

using namespace std::chrono_literals;

namespace {

constexpr const char* name = "org.freedesktop.ScreenSaver";

class InhibitTest : public DemoBusTest {
  protected:
    InhibitTest()
    {
        daemon.owners[name] = ":1.3";
        inhibit.add_commands(registry);
        daemon.answer("Inhibit", {Value::uint32(42)});
        daemon.answer("UnInhibit", {});
        // nothing inhibits before the program does
        daemon.on("IsInhibited", [this](const Message& call) {
            const bool now = daemon.sent_of("Inhibit").size() > refused;
            return Message::reply_to(call, {Value::boolean(now)});
        });
    }

    size_t refused = 0; //!< calls of `Inhibit` that took nothing
    tiny::demo::Inhibit inhibit{session, timers, emitter()};
};

} // namespace

TEST_F(InhibitTest, the_service_of_the_specification_is_asked)
{
    const Result result = run("inhibit on reason='a film'");
    EXPECT_EQ(result.outcome, Outcome::Ok);
    EXPECT_EQ(result.data.dump(), R"({"cookie":42,"session_manager":true})");
    const Message call = daemon.sent_of("Inhibit").back();
    EXPECT_EQ(call.destination, name);
    EXPECT_EQ(call.path, "/org/freedesktop/ScreenSaver");
    EXPECT_EQ(call.interface, name);
    EXPECT_EQ(call.arg(0).as_string(), "tiny-demo");
    EXPECT_EQ(call.arg(1).as_string(), "a film");
    EXPECT_EQ(daemon.sent_of("IsInhibited").back().arg(0).as_uint(), 8u);
    EXPECT_TRUE(daemon.sent_of("IsInhibited").back().no_auto_start);
    EXPECT_TRUE(inhibit.active());
    EXPECT_EQ(run("inhibit state").data.dump(),
              R"({"inhibited":true,"cookie":42})");
    EXPECT_EQ(run("inhibit on").outcome, Outcome::Fail);

    EXPECT_EQ(run("inhibit off").outcome, Outcome::Ok);
    EXPECT_EQ(daemon.sent_of("UnInhibit").back().arg(0).as_uint(), 42u);
    EXPECT_FALSE(inhibit.active());
    EXPECT_EQ(run("inhibit state").data.dump(), R"({"inhibited":false})");
    EXPECT_EQ(run("inhibit off").outcome, Outcome::Fail);
}

TEST_F(InhibitTest, without_the_session_manager_a_person_has_to_look)
{
    daemon.fail("IsInhibited", "org.freedesktop.DBus.Error.ServiceUnknown");
    EXPECT_EQ(run("inhibit on").outcome, Outcome::Manual);
    EXPECT_TRUE(inhibit.active());
}

TEST_F(InhibitTest, a_session_manager_that_does_not_see_it_fails)
{
    daemon.answer("IsInhibited", {Value::boolean(false)});
    start("inhibit on");
    EXPECT_EQ(run("inhibit off").outcome, Outcome::Fail); // still asking
    for (int i = 0; i < tiny::demo::Inhibit::attempts; ++i) {
        later(1s);
    }
    ASSERT_EQ(results.size(), 2u);
    EXPECT_EQ(results.back().outcome, Outcome::Fail);
    // and once before the call
    EXPECT_EQ(daemon.sent_of("IsInhibited").size(),
              static_cast<size_t>(tiny::demo::Inhibit::attempts) + 1);
}

TEST_F(InhibitTest, another_inhibition_proves_nothing_about_this_one)
{
    daemon.answer("IsInhibited", {Value::boolean(true)});
    const Result result = run("inhibit on");
    EXPECT_EQ(result.outcome, Outcome::Manual);
    EXPECT_EQ(result.data.dump(), R"({"cookie":42,"session_manager":true})");
}

TEST_F(InhibitTest, an_inhibition_that_is_lost_while_it_is_checked_fails)
{
    daemon.answer("IsInhibited", {Value::boolean(false)});
    start("inhibit on");
    daemon.set_owner(name, "");
    daemon.pump();
    daemon.answer("IsInhibited", {Value::boolean(true)});
    later(1s);
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results.back().outcome, Outcome::Fail);
    EXPECT_FALSE(inhibit.active());
}

TEST_F(InhibitTest, a_connection_lost_while_it_is_checked_fails)
{
    daemon.answer("IsInhibited", {Value::boolean(false)});
    start("inhibit on");
    daemon.close();
    later(1s);
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results.back().outcome, Outcome::Fail);
    EXPECT_FALSE(inhibit.active());
}

TEST_F(InhibitTest, what_the_service_answers_wrong_is_told)
{
    daemon.fail("Inhibit", "org.freedesktop.DBus.Error.ServiceUnknown");
    EXPECT_EQ(run("inhibit on").outcome, Outcome::Unsupported);
    daemon.answer("Inhibit", {Value::string("no number")});
    EXPECT_EQ(run("inhibit on").outcome, Outcome::Fail);
    daemon.answer("Inhibit", {Value::uint32(0)}); // 0 is a cookie too
    refused = 2;
    EXPECT_EQ(run("inhibit on").outcome, Outcome::Ok);
    daemon.fail("UnInhibit", "org.freedesktop.DBus.Error.Failed");
    EXPECT_EQ(run("inhibit off").outcome, Outcome::Fail);
    EXPECT_TRUE(inhibit.active());
}

TEST_F(InhibitTest, a_service_that_goes_away_takes_the_inhibition_with_it)
{
    run("inhibit on");
    daemon.set_owner(name, "");
    daemon.pump();
    EXPECT_FALSE(inhibit.active());
    EXPECT_EQ(events,
              std::vector<std::string>{
                      R"({"event":"inhibit.lost","data":{"cookie":42}})"});
}

TEST_F(InhibitTest, a_service_that_starts_for_the_call_loses_nothing)
{
    daemon.owners[name] = "";
    daemon.on("Inhibit", [this](const Message& call) {
        daemon.set_owner(name, ":1.8");
        return Message::reply_to(call, {Value::uint32(1)});
    });
    run("inhibit on");
    daemon.pump();
    EXPECT_TRUE(inhibit.active());
    EXPECT_TRUE(events.empty());
}

TEST_F(InhibitTest, a_connection_that_sends_nothing_is_told)
{
    run("inhibit on");
    daemon.refuse = true;
    EXPECT_EQ(run("inhibit off").outcome, Outcome::Fail);
    daemon.refuse = false;
    run("inhibit off");
    daemon.refuse = true;
    EXPECT_EQ(run("inhibit on").outcome, Outcome::Error);
    daemon.refuse = false;
    daemon.close();
    EXPECT_EQ(run("inhibit on").outcome, Outcome::Unsupported);
    EXPECT_EQ(run("inhibit off").outcome, Outcome::Unsupported);
}

TEST_F(InhibitTest, a_check_that_cannot_be_asked_leaves_it_to_a_person)
{
    daemon.on("Inhibit", [this](const Message& call) {
        daemon.refuse = true;
        return Message::reply_to(call, {Value::uint32(5)});
    });
    // the reply is delivered while nothing can be sent any more
    EXPECT_EQ(run("inhibit on").outcome, Outcome::Manual);
}
