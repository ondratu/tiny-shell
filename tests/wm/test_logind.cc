#include <gtest/gtest.h>

#include <fcntl.h>
#include <unistd.h>

#include <memory>
#include <string>
#include <vector>

#include "fake_bus.h"
#include "fake_logind.h"
#include "wm/logind.h"

using tiny::dbus::Value;
using tiny::wm::Logind;
using tiny::wm::PowerAction;

namespace {

class LogindTest : public ::testing::Test {
  protected:
    LogindTest() = default;

    //! logind runs on the bus
    FakeLogind& service()
    {
        fake = std::make_unique<FakeLogind>(daemon);
        return *fake;
    }

    Logind& start(const std::string& session_id = "1")
    {
        logind = std::make_unique<Logind>(daemon.connect(timers), session_id,
                                          123);
        logind->on_changed = [this] { ++changes; };
        logind->on_sleep = [this](bool going) { sleeps.push_back(going); };
        logind->on_lock = [this] { ++locks; };
        daemon.pump();
        return *logind;
    }

    tiny::Timers timers;
    FakeDaemon daemon;
    std::unique_ptr<FakeLogind> fake;
    std::unique_ptr<Logind> logind;
    std::vector<bool> sleeps;
    int changes = 0;
    int locks = 0;
};

TEST_F(LogindTest, without_logind_nothing_is_known)
{
    daemon.fail("StartServiceByName",
                "org.freedesktop.DBus.Error.ServiceUnknown");
    Logind& shell = start();
    for (const PowerAction action : tiny::wm::power_actions) {
        EXPECT_FALSE(shell.offers(action).has_value());
    }
    shell.delay_sleep(true);
    shell.set_locked_hint(true);
    daemon.pump();
    EXPECT_FALSE(shell.delays_sleep());
    EXPECT_EQ(shell.get_session(), "");
    EXPECT_TRUE(daemon.sent_of("Inhibit").empty());
    EXPECT_TRUE(daemon.sent_of("SetLockedHint").empty());
    EXPECT_EQ(daemon.sent_of("StartServiceByName").size(), 1u);
}

TEST_F(LogindTest, tells_what_logind_offers)
{
    service();
    daemon.answer("CanPowerOff", {Value::string("challenge")});
    daemon.answer("CanSuspend", {Value::string("no")});
    daemon.fail("CanReboot", tiny::dbus::error::unknown_method);
    Logind& shell = start();
    EXPECT_FALSE(shell.offers(PowerAction::Reboot).has_value());
    EXPECT_EQ(shell.offers(PowerAction::PowerOff), true);
    EXPECT_EQ(shell.offers(PowerAction::Suspend), false);
    EXPECT_EQ(shell.offers(PowerAction::Hibernate), false);
    EXPECT_EQ(changes, 3);
}

TEST_F(LogindTest, what_an_inhibitor_holds_up_is_still_offered)
{
    service();
    daemon.answer("CanReboot", {Value::string("inhibited")});
    daemon.answer("CanPowerOff", {Value::string("inhibitor-blocked")});
    daemon.answer("CanSuspend", {Value::string("challenge-inhibitor-blocked")});
    const Logind& shell = start();
    EXPECT_EQ(shell.offers(PowerAction::Reboot), true);
    EXPECT_EQ(shell.offers(PowerAction::PowerOff), true);
    EXPECT_EQ(shell.offers(PowerAction::Suspend), true);
}

TEST_F(LogindTest, a_refresh_asks_again_what_logind_offers)
{
    service();
    Logind& shell = start();
    ASSERT_EQ(shell.offers(PowerAction::Hibernate), false);
    daemon.answer("CanHibernate", {Value::string("yes")});
    daemon.fail("CanReboot", "org.freedesktop.DBus.Error.NoReply");
    changes = 0;

    shell.refresh();
    daemon.pump();

    EXPECT_EQ(shell.offers(PowerAction::Hibernate), true);
    EXPECT_EQ(shell.offers(PowerAction::Reboot), true); // what was known stays
    EXPECT_EQ(changes, 1);
}

TEST_F(LogindTest, a_refresh_without_logind_asks_nothing)
{
    daemon.fail("StartServiceByName",
                "org.freedesktop.DBus.Error.ServiceUnknown");
    Logind& shell = start();
    shell.refresh();
    daemon.pump();
    EXPECT_TRUE(daemon.sent_of("CanReboot").empty());
}

TEST_F(LogindTest, a_logind_that_goes_away_is_asked_again_when_it_is_back)
{
    const FakeLogind& login = service();
    Logind& shell = start();
    shell.delay_sleep(true);
    daemon.pump();
    ASSERT_TRUE(shell.delays_sleep());
    changes = 0;
    daemon.set_owner(FakeLogind::name, "");
    daemon.pump();
    EXPECT_FALSE(shell.offers(PowerAction::Reboot).has_value());
    EXPECT_FALSE(shell.delays_sleep());
    EXPECT_TRUE(login.released(0));
    EXPECT_EQ(shell.get_session(), "");
    EXPECT_EQ(changes, 1);
    daemon.set_owner(FakeLogind::name, ":1.30");
    daemon.pump();
    EXPECT_EQ(shell.offers(PowerAction::Reboot), true);
    EXPECT_TRUE(shell.delays_sleep());
    EXPECT_EQ(shell.get_session(), FakeLogind::session_path);
}

TEST_F(LogindTest, a_sleep_waits_for_the_shell_when_it_is_wanted)
{
    const FakeLogind& login = service();
    Logind& shell = start();
    EXPECT_TRUE(daemon.sent_of("Inhibit").empty()); // not asked for
    shell.delay_sleep(true);
    shell.delay_sleep(true); // asked once
    daemon.pump();
    const auto asked = daemon.sent_of("Inhibit");
    ASSERT_EQ(asked.size(), 1u);
    EXPECT_EQ(asked[0].arg(0).as_string(), "sleep");
    EXPECT_EQ(asked[0].arg(3).as_string(), "delay");
    EXPECT_TRUE(shell.delays_sleep());
    EXPECT_FALSE(login.released(0));

    login.sleep(true);
    EXPECT_EQ(sleeps, std::vector<bool>{true});
    shell.sleep_ready();
    EXPECT_TRUE(login.released(0));
    daemon.pump();
    EXPECT_EQ(daemon.sent_of("Inhibit").size(), 1u); // not while it sleeps

    login.sleep(false);
    daemon.pump();
    EXPECT_EQ(sleeps, (std::vector<bool>{true, false}));
    EXPECT_TRUE(shell.delays_sleep()); // for the next time
    shell.delay_sleep(false);
    EXPECT_TRUE(login.released(1));
}

TEST_F(LogindTest, only_logind_is_believed_about_the_sleep)
{
    service();
    start();
    daemon.signal(":1.66", FakeLogind::path, FakeLogind::manager,
                  "PrepareForSleep", {Value::boolean(true)});
    daemon.signal(":1.66", FakeLogind::session_path,
                  "org.freedesktop.login1.Session", "Lock");
    EXPECT_TRUE(sleeps.empty());
    EXPECT_EQ(locks, 0);
}

TEST_F(LogindTest, a_delay_that_comes_during_the_sleep_is_given_back)
{
    const FakeLogind& login = service();
    Logind& shell = start();
    shell.delay_sleep(true);
    login.sleep(true); // before the answer to Inhibit
    daemon.pump();
    EXPECT_FALSE(shell.delays_sleep());
    EXPECT_TRUE(login.released(0));
}

TEST_F(LogindTest, a_refused_delay_is_said_once)
{
    service();
    daemon.fail("Inhibit", "org.freedesktop.DBus.Error.AccessDenied",
                "not for you");
    Logind& shell = start();
    ::testing::internal::CaptureStderr();
    shell.delay_sleep(true);
    daemon.pump();
    shell.delay_sleep(true);
    daemon.pump();
    const std::string said = ::testing::internal::GetCapturedStderr();
    EXPECT_NE(said.find("not for you"), std::string::npos);
    EXPECT_EQ(said.find("not for you"), said.rfind("not for you"));
    EXPECT_FALSE(shell.delays_sleep());
}

TEST_F(LogindTest, the_lock_of_the_session_is_followed)
{
    const FakeLogind& login = service();
    Logind& shell = start("7");
    EXPECT_EQ(daemon.sent_of("GetSession").at(0).arg(0).as_string(), "7");
    EXPECT_TRUE(daemon.sent_of("GetSessionByPID").empty());
    EXPECT_EQ(shell.get_session(), FakeLogind::session_path);
    login.lock_session();
    EXPECT_EQ(locks, 1);
    daemon.signal(FakeLogind::owner, FakeLogind::session_path,
                  "org.freedesktop.login1.Session", "Unlock");
    EXPECT_EQ(locks, 1); // only the password unlocks
}

TEST_F(LogindTest, without_the_id_of_the_session_the_process_finds_it)
{
    service();
    start("");
    EXPECT_TRUE(daemon.sent_of("GetSession").empty());
    EXPECT_EQ(daemon.sent_of("GetSessionByPID").at(0).arg(0).as_uint(), 123u);
}

TEST_F(LogindTest, a_stale_id_of_the_session_is_not_the_end)
{
    service();
    daemon.fail("GetSession", "org.freedesktop.login1.NoSuchSession");
    Logind& shell = start("99");
    EXPECT_EQ(daemon.sent_of("GetSessionByPID").size(), 1u);
    EXPECT_EQ(shell.get_session(), FakeLogind::session_path);
}

TEST_F(LogindTest, a_shell_outside_of_a_session_has_none)
{
    service();
    daemon.fail("GetSession", "org.freedesktop.login1.NoSuchSession");
    daemon.fail("GetSessionByPID", "org.freedesktop.login1.NoSessionForPID");
    EXPECT_EQ(start().get_session(), "");
}

TEST_F(LogindTest, a_session_that_is_no_path_is_ignored)
{
    service();
    daemon.answer("GetSession", {Value::string("nonsense")});
    EXPECT_EQ(start().get_session(), "");
}

TEST_F(LogindTest, tells_whether_the_screen_is_locked)
{
    service();
    logind = std::make_unique<Logind>(daemon.connect(timers), "1", 123);
    logind->set_locked_hint(true); // before the session is known
    daemon.pump();
    logind->set_locked_hint(true); // no change
    logind->set_locked_hint(false);
    const auto told = daemon.sent_of("SetLockedHint");
    ASSERT_EQ(told.size(), 2u);
    EXPECT_EQ(told[0].path, FakeLogind::session_path);
    EXPECT_TRUE(told[0].arg(0).as_bool());
    EXPECT_FALSE(told[1].arg(0).as_bool());
}

TEST_F(LogindTest, carries_out_an_action)
{
    service();
    Logind& shell = start();
    std::vector<std::string> failures;
    const auto failed = [&](const std::string& why) {
        failures.push_back(why);
    };
    daemon.answer("Suspend", {});
    shell.perform(PowerAction::Suspend, failed);
    daemon.fail("Hibernate", "a.b.No", "no swap");
    shell.perform(PowerAction::Hibernate, failed);
    daemon.fail("PowerOff", tiny::dbus::error::disconnected);
    shell.perform(PowerAction::PowerOff, failed);
    daemon.pump();
    EXPECT_TRUE(daemon.sent_of("Suspend").at(0).arg(0).as_bool());
    EXPECT_EQ(failures, std::vector<std::string>{"no swap"});
    daemon.refuse = true;
    shell.perform(PowerAction::Reboot, failed);
    EXPECT_EQ(failures.size(), 2u);
    shell.perform(PowerAction::Reboot, nullptr);
    daemon.refuse = false;
    daemon.fail("Reboot", "a.b.No");
    shell.perform(PowerAction::Reboot, nullptr);
    daemon.pump();
}

} // namespace
