#include "host_fixture.h"

#include <filesystem>
#include <fstream>
#include <memory>

#include "fake_bus.h"

#ifdef TINY_HAVE_LUA

// The readers of the battery plugin that are not Linux: the module of NetBSD
// is a function from the text of envstat to the charge and the state, so the
// test replaces plugin.lua by a script that feeds it the files of
// tests/plugin/battery/ and waits for the script to say that it is done.

namespace {

namespace fs = std::filesystem;

const char* const prelude = R"LUA(
local function eq(got, want, what)
    if got ~= want then
        tiny.log("FAIL " .. what .. ": got " .. tostring(got) .. ", want " .. tostring(want))
    end
end
local function fixture(name)
    return assert(tiny.read_file(tiny.plugin.dir .. "/fixtures/" .. name))
end
)LUA";

class BatteryTest : public HostTest {
  protected:
    void SetUp() override
    {
        source = "data/tiny-shell/plugins/battery";
        if (!fs::exists(source)) {
            GTEST_SKIP() << "run from the directory of the sources";
        }
    }

    //! Runs the script in the plugin; true when it said DONE and nothing FAIL
    bool run(const std::string& body)
    {
        const fs::path dir = tree.path / "bat";
        tree.add("bat", std::string(prelude) + body + "\ntiny.log('DONE')\n");
        for (const auto& entry : fs::directory_iterator(source)) {
            if (entry.path().extension() == ".lua" &&
                entry.path().filename() != "plugin.lua") {
                fs::copy_file(entry.path(), dir / entry.path().filename(),
                              fs::copy_options::overwrite_existing);
            }
        }
        fs::create_directories(dir / "fixtures");
        for (const auto& entry :
             fs::directory_iterator("tests/plugin/battery")) {
            fs::copy_file(entry.path(),
                          dir / "fixtures" / entry.path().filename(),
                          fs::copy_options::overwrite_existing);
        }
        PluginHost host(services);
        host.apply(tree.find(), config);
        const bool finished =
                loop.run_until([&] { return logged("plugin bat: DONE"); });
        for (const std::string& line : lines) {
            if (line.find("FAIL") != std::string::npos) {
                ADD_FAILURE() << line;
            }
        }
        EXPECT_EQ(host.error_of("bat"), "");
        EXPECT_TRUE(finished) << "the script did not finish";
        host.stop();
        return finished;
    }

    fs::path source;
};

} // namespace

TEST_F(BatteryTest, upower_gives_the_charge_and_the_state)
{
    EXPECT_TRUE(run(R"LUA(
local upower = require("upower")
local info = upower.parse({IsPresent = true, Percentage = 83.6, State = 1, WarningLevel = 1})
eq(info.percent, 84, "rounded")
eq(info.state, "charging", "state 1")
eq(info.warning, 1, "no warning")
eq(upower.parse({IsPresent = true, Percentage = 50, State = 2}).state, "discharging", "state 2")
eq(upower.parse({IsPresent = true, Percentage = 0, State = 3}).state, "discharging", "empty")
eq(upower.parse({IsPresent = true, Percentage = 100, State = 4}).state, "full", "fully charged")
eq(upower.parse({IsPresent = true, Percentage = 90, State = 5}).state, "full", "pending charge is on mains")
eq(upower.parse({IsPresent = true, Percentage = 90, State = 6}).state, "discharging", "pending discharge")
eq(upower.parse({IsPresent = true, Percentage = 90, State = 0}).state, "discharging", "unknown")
eq(upower.parse({IsPresent = true, Percentage = 90}).state, "discharging", "no state")
eq(upower.parse({IsPresent = true, Percentage = 190, State = 4}).percent, 100, "capped")
eq(upower.parse({IsPresent = true, Percentage = -3, State = 2}).percent, 0, "not below zero")
eq(upower.parse({IsPresent = true, Percentage = 50, State = 2, WarningLevel = 9}).warning, nil, "unknown warning")
)LUA"));
}

TEST_F(BatteryTest, upower_without_a_battery_or_a_charge_shows_nothing)
{
    EXPECT_TRUE(run(R"LUA(
local upower = require("upower")
eq(upower.parse({IsPresent = false, Percentage = 0, State = 0}), nil, "not present")
eq(upower.parse({Percentage = 50}), nil, "no IsPresent")
eq(upower.parse({IsPresent = true}), nil, "no charge")
eq(upower.parse({IsPresent = true, Percentage = 0/0}), nil, "not a number")
eq(upower.parse(nil), nil, "nothing")
eq(upower.parse("text"), nil, "not a table")
)LUA"));
}

TEST_F(BatteryTest, a_warning_is_for_a_battery_that_is_not_on_mains)
{
    EXPECT_TRUE(run(R"LUA(
local alert = require("alert")
eq(alert.level({percent = 40, state = "discharging"}), nil, "enough")
eq(alert.level({percent = 15, state = "discharging"}), "low", "low")
eq(alert.level({percent = 16, state = "discharging"}), nil, "not yet")
eq(alert.level({percent = 5, state = "discharging"}), "critical", "critical")
eq(alert.level({percent = 3, state = "charging"}), nil, "charging")
eq(alert.level({percent = 3, state = "full"}), nil, "on mains")
eq(alert.level(nil), nil, "no battery")
)LUA"));
}

TEST_F(BatteryTest, a_warning_of_upower_is_believed_over_the_charge)
{
    EXPECT_TRUE(run(R"LUA(
local alert = require("alert")
eq(alert.level({percent = 40, state = "discharging", warning = 3}), "low", "low by time")
eq(alert.level({percent = 40, state = "discharging", warning = 4}), "critical", "critical")
eq(alert.level({percent = 40, state = "discharging", warning = 5}), "critical", "action")
eq(alert.level({percent = 10, state = "discharging", warning = 1}), nil, "UPower says none")
eq(alert.level({percent = 10, state = "discharging", warning = 2}), nil, "UPower says on battery")
)LUA"));
}

TEST_F(BatteryTest, a_warning_is_told_once_and_again_when_it_is_worse)
{
    EXPECT_TRUE(run(R"LUA(
local alert = require("alert")
eq(alert.worse(nil, "low"), true, "the first")
eq(alert.worse("low", "low"), false, "not twice")
eq(alert.worse("low", "critical"), true, "worse")
eq(alert.worse("critical", "critical"), false, "not twice")
eq(alert.worse("critical", "low"), false, "better")
eq(alert.worse("low", nil), false, "no warning")
eq(alert.worse(nil, nil), false, "nothing")
local text = alert.content("low", {percent = 12}).text
eq(text, "Battery low: 12 %", "the text")
eq(alert.content("critical", {percent = 4}).text, "Battery almost empty: 4 %", "critical")
eq(alert.content("low", {percent = 12}).level, 0.12, "the bar")
)LUA"));
}

TEST_F(BatteryTest, a_critical_charge_can_sleep_the_computer)
{
    EXPECT_TRUE(run(R"LUA(
local alert = require("alert")
eq(alert.action("suspend", "critical"), "suspend", "suspend")
eq(alert.action("hibernate", "critical"), "hibernate", "hibernate")
eq(alert.action("nothing", "critical"), nil, "nothing is the default")
eq(alert.action("suspend", "low"), nil, "only a critical charge")
eq(alert.action("suspend", nil), nil, "no warning")
eq(alert.action("bogus", "critical"), nil, "unknown")
eq(alert.content("critical", {percent = 4}, "suspend").text,
   "Battery almost empty: 4 %, suspends in 30 s", "told before")
eq(alert.content("critical", {percent = 4}, "hibernate").text,
   "Battery almost empty: 4 %, hibernates in 30 s", "told before")
)LUA"));
}

TEST_F(BatteryTest, openbsd_reads_the_charge_and_the_state)
{
    EXPECT_TRUE(run(R"LUA(
local openbsd = require("openbsd")
local info = openbsd.parse(fixture("openbsd-discharging.txt"))
eq(info.percent, 85, "the percentage of the charge")
eq(info.state, "discharging", "adapter not connected")
info = openbsd.parse(fixture("openbsd-charging.txt"))
eq(info.percent, 40, "the percentage while charging")
eq(info.state, "charging", "charging")
eq(openbsd.parse(fixture("openbsd-full.txt")).state, "full", "full on mains")
)LUA"));
}

TEST_F(BatteryTest, openbsd_without_a_battery_shows_nothing_not_zero_percent)
{
    EXPECT_TRUE(run(R"LUA(
local openbsd = require("openbsd")
eq(openbsd.parse(fixture("openbsd-no-battery.txt")), nil, "absent battery")
eq(openbsd.parse(""), nil, "no output")
)LUA"));
}

TEST_F(BatteryTest, netbsd_on_mains_and_not_charging_is_full)
{
    EXPECT_TRUE(run(R"LUA(
local info = require("netbsd").parse(fixture("netbsd-mains.txt"))
eq(info.percent, 96, "the percentage of the charge")
eq(info.state, "full", "on mains, not charging")
)LUA"));
}

TEST_F(BatteryTest, netbsd_charging_is_charging)
{
    EXPECT_TRUE(run(R"LUA(
local info = require("netbsd").parse(fixture("netbsd-charging.txt"))
eq(info.percent, 71, "the percentage of the charge")
eq(info.state, "charging", "charging")
)LUA"));
}

TEST_F(BatteryTest, netbsd_without_the_adapter_connected_is_discharging)
{
    EXPECT_TRUE(run(R"LUA(
local info = require("netbsd").parse(fixture("netbsd-discharging.txt"))
eq(info.percent, 50, "the percentage of the charge")
eq(info.state, "discharging", "on battery")
)LUA"));
}

TEST_F(BatteryTest, netbsd_without_a_battery_or_with_an_empty_bay_shows_nothing)
{
    EXPECT_TRUE(run(R"LUA(
local netbsd = require("netbsd")
eq(netbsd.parse(fixture("netbsd-no-battery.txt")), nil, "no battery device")
eq(netbsd.parse(fixture("netbsd-empty-bay.txt")), nil, "battery not present")
eq(netbsd.parse(""), nil, "no output")
)LUA"));
}

TEST_F(BatteryTest, netbsd_charge_above_the_last_full_capacity_is_one_hundred)
{
    EXPECT_TRUE(run(R"LUA(
local text = fixture("netbsd-mains.txt"):gsub("%(96.20%%%)", "(103.50%%)")
local info = require("netbsd").parse(text)
eq(info.percent, 100, "the percentage is capped")
)LUA"));
}

TEST_F(BatteryTest, netbsd_averages_two_batteries_and_one_charging_wins)
{
    EXPECT_TRUE(run(R"LUA(
local text = fixture("netbsd-discharging.txt") ..
    fixture("netbsd-charging.txt"):gsub("acpibat0", "acpibat1"):gsub("acpiacad0", "acpiacad1")
local info = require("netbsd").parse(text)
eq(info.percent, 61, "the average of 50 and 71")
eq(info.state, "charging", "one of them charges")
)LUA"));
}

namespace {

using tiny::dbus::Bus;
using tiny::dbus::BusType;
using tiny::dbus::Message;
using tiny::dbus::Value;

//! The whole plugin on a bus without a daemon that plays UPower
class BatteryUpowerTest : public HostTest {
  protected:
    void SetUp() override
    {
        source = "data/tiny-shell/plugins/battery";
        if (!fs::exists(source)) {
            GTEST_SKIP() << "run from the directory of the sources";
        }
        services.connect_bus = [this](BusType,
                                      std::string&) -> std::unique_ptr<Bus> {
            ++connects;
            return daemon.connect(loop.timers);
        };
        services.show_osd = [this](const tiny::wm::OsdContent& content,
                                   std::chrono::milliseconds) {
            shown.push_back(content.text);
        };
        services.can_sleep = [this](const std::string&) { return can_sleep; };
        services.sleep = [this](const std::string& action) {
            slept.push_back(action);
            return sleep_works;
        };
        daemon.set_owner("org.freedesktop.UPower", ":1.7");
        daemon.on("GetAll", [this](const Message& call) {
            ++asked;
            if (!error.empty()) {
                return std::optional<Message>(
                        Message::error_to(call, error, "no"));
            }
            return std::optional<Message>(Message::reply_to(call, {props()}));
        });
    }

    //! What the display device says now
    Value props() const
    {
        std::vector<std::pair<std::string, Value>> items{
                {"IsPresent", Value::variant(Value::boolean(present))},
                {"Percentage", Value::variant(Value::real(percent))},
                {"State", Value::variant(Value::uint32(state))},
                {"TimeToEmpty", Value::variant(Value::int64(900))}};
        if (warning != 0) { // 0: this UPower gives no level
            items.emplace_back("WarningLevel",
                               Value::variant(Value::uint32(warning)));
        }
        return Value::dictionary(std::move(items));
    }

    //! Replaces `from` by `to` once in a file of the copy of the plugin
    static void change(const fs::path& file, const std::string& from,
                       const std::string& to)
    {
        std::ifstream in(file);
        std::string text{std::istreambuf_iterator<char>(in),
                         std::istreambuf_iterator<char>()};
        in.close();
        const size_t at = text.find(from);
        ASSERT_NE(at, std::string::npos) << from;
        text.replace(at, from.size(), to);
        std::ofstream(file) << text;
    }

    void start(bool warn = true)
    {
        base = panel_children();
        fs::copy(source, tree.path / "bat", fs::copy_options::recursive);
        if (!critical.empty()) {
            change(tree.path / "bat" / "plugin.ini",
                   "choices = nothing=Do nothing;suspend=Suspend;hibernate="
                   "Hibernate\ndefault = nothing",
                   "choices = nothing=Do nothing;suspend=Suspend;hibernate="
                   "Hibernate\ndefault = " +
                           critical);
            // seconds instead of half a minute
            const fs::path alert = tree.path / "bat" / "alert.lua";
            change(alert, "alert.GRACE = 30", "alert.GRACE = 1");
            change(alert, "alert.RETRY = 10", "alert.RETRY = 1");
            change(alert, "alert.AFTER = 60",
                   "alert.AFTER = " + std::to_string(after));
        }
        if (!warn) {
            const fs::path ini = tree.path / "bat" / "plugin.ini";
            std::ifstream in(ini);
            std::string text{std::istreambuf_iterator<char>(in),
                             std::istreambuf_iterator<char>()};
            const size_t at = text.find("[setting.warn]");
            const size_t yes = text.find("default = yes", at);
            text.replace(yes, 13, "default = no");
            std::ofstream(ini) << text;
        }
        host = std::make_unique<PluginHost>(services);
        host->apply(tree.find(), config);
        EXPECT_EQ(host->error_of("bat"), "");
        settle();
    }

    void settle(std::chrono::milliseconds time = 100ms)
    {
        loop.run_until(
                [&] {
                    daemon.pump();
                    return false;
                },
                time);
    }

    //! A change that UPower announces
    void announce(const std::string& property)
    {
        daemon.signal(":1.7", "/org/freedesktop/UPower/devices/DisplayDevice",
                      "org.freedesktop.DBus.Properties", "PropertiesChanged",
                      {Value::string("org.freedesktop.UPower.Device"),
                       Value::dictionary(
                               {{property, Value::variant(Value::real(1))}}),
                       Value::strings({})});
        settle();
    }

    FakeDaemon daemon;
    fs::path source;
    std::unique_ptr<PluginHost> host; //!< first to go: it uses the bus
    std::vector<std::string> shown;
    std::vector<std::string> slept; //!< what `tiny.sleep` was asked for
    std::string critical;           //!< the setting; empty: the default
    bool can_sleep = true;
    bool sleep_works = true; //!< the shell starts the sleep
    int after = 5;           //!< seconds until a critical charge is told again
    std::string error;
    bool present = true;
    double percent = 12;
    uint32_t state = 2;
    uint32_t warning = 0;
    int connects = 0;
    int asked = 0;
    size_t base = 0; //!< the children of the panel before the plugin
};

} // namespace

TEST_F(BatteryUpowerTest, the_battery_is_in_the_panel_by_what_upower_says)
{
    start();
    EXPECT_EQ(connects, 1);
    EXPECT_EQ(asked, 1);
    EXPECT_EQ(panel_children(), base + 1);
}

TEST_F(BatteryUpowerTest, a_computer_without_a_battery_shows_nothing)
{
    present = false;
    start();
    EXPECT_EQ(asked, 1);
    EXPECT_EQ(panel_children(), base);
    EXPECT_TRUE(shown.empty());
}

TEST_F(BatteryUpowerTest, a_low_charge_is_told_on_the_screen_once)
{
    start();
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_EQ(shown[0], "Battery low: 12 %");
    announce("Percentage");
    announce("Percentage");
    EXPECT_EQ(shown.size(), 1u);
}

TEST_F(BatteryUpowerTest, a_worse_charge_is_told_again_and_a_charger_resets_it)
{
    start();
    percent = 4;
    announce("Percentage");
    ASSERT_EQ(shown.size(), 2u);
    EXPECT_EQ(shown[1], "Battery almost empty: 4 %");
    state = 1; // the charger is connected
    announce("State");
    EXPECT_EQ(shown.size(), 2u);
    state = 2;
    percent = 10;
    announce("State");
    ASSERT_EQ(shown.size(), 3u);
    EXPECT_EQ(shown[2], "Battery low: 10 %");
}

TEST_F(BatteryUpowerTest, the_level_of_upower_decides_when_it_gives_one)
{
    percent = 60;
    warning = 3;
    start();
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_EQ(shown[0], "Battery low: 60 %");
}

TEST_F(BatteryUpowerTest, a_charge_that_is_enough_is_not_told)
{
    percent = 80;
    start();
    EXPECT_TRUE(shown.empty());
}

TEST_F(BatteryUpowerTest, the_setting_turns_the_warning_off)
{
    start(false);
    EXPECT_EQ(panel_children(), base + 1);
    EXPECT_TRUE(shown.empty());
}

TEST_F(BatteryUpowerTest, a_critical_charge_suspends_after_a_warning)
{
    critical = "suspend";
    percent = 4;
    start();
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_EQ(shown[0], "Battery almost empty: 4 %, suspends in 1 s");
    EXPECT_TRUE(slept.empty());
    settle(1500ms);
    EXPECT_EQ(slept, std::vector<std::string>{"suspend"});
    // once for this charge, not again at the next look
    announce("Percentage");
    settle(1500ms);
    EXPECT_EQ(slept.size(), 1u);
}

TEST_F(BatteryUpowerTest, a_sleep_that_did_not_start_is_tried_again)
{
    critical = "suspend";
    percent = 4;
    sleep_works = false; // another program holds the keyboard
    start();
    settle(1500ms);
    EXPECT_EQ(slept.size(), 1u);
    sleep_works = true;
    settle(1300ms);
    EXPECT_EQ(slept, (std::vector<std::string>{"suspend", "suspend"}));
}

TEST_F(BatteryUpowerTest, a_computer_that_wakes_up_critical_is_warned_again)
{
    critical = "suspend";
    percent = 4;
    after = 1;
    start();
    settle(3500ms);
    EXPECT_EQ(slept.size(), 2u);
    ASSERT_EQ(shown.size(), 2u);
    EXPECT_EQ(shown[1], shown[0]);
}

TEST_F(BatteryUpowerTest, a_charger_that_came_while_asleep_is_believed)
{
    critical = "suspend";
    percent = 4;
    start();
    state = 1; // connected, and UPower was not heard
    settle(1500ms);
    EXPECT_TRUE(slept.empty());
}

TEST_F(BatteryUpowerTest, a_critical_charge_can_hibernate)
{
    critical = "hibernate";
    percent = 4;
    start();
    settle(1500ms);
    EXPECT_EQ(slept, std::vector<std::string>{"hibernate"});
}

TEST_F(BatteryUpowerTest, a_charger_in_time_keeps_the_computer_awake)
{
    critical = "suspend";
    percent = 4;
    start();
    state = 1; // the charger is connected
    announce("State");
    settle(1500ms);
    EXPECT_TRUE(slept.empty());
}

TEST_F(BatteryUpowerTest, a_low_charge_does_not_sleep_the_computer)
{
    critical = "suspend";
    start(); // 12 %
    settle(1500ms);
    EXPECT_TRUE(slept.empty());
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_EQ(shown[0], "Battery low: 12 %");
}

TEST_F(BatteryUpowerTest, nothing_is_the_default_action)
{
    percent = 4;
    start();
    settle(100ms);
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_EQ(shown[0], "Battery almost empty: 4 %");
    EXPECT_TRUE(slept.empty());
}

TEST_F(BatteryUpowerTest, a_computer_that_cannot_sleep_only_gets_the_warning)
{
    critical = "suspend";
    can_sleep = false;
    percent = 4;
    start();
    settle(1500ms);
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_EQ(shown[0], "Battery almost empty: 4 %");
    EXPECT_TRUE(slept.empty());
}

TEST_F(BatteryUpowerTest, the_sleep_is_told_even_when_the_warning_is_off)
{
    critical = "suspend";
    percent = 4;
    start(false);
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_EQ(shown[0], "Battery almost empty: 4 %, suspends in 1 s");
}

TEST_F(BatteryUpowerTest, only_what_is_shown_makes_a_new_look)
{
    percent = 80;
    start();
    ASSERT_EQ(asked, 1);
    announce("TimeToEmpty");
    announce("Voltage");
    EXPECT_EQ(asked, 1);
    announce("Percentage");
    EXPECT_EQ(asked, 2);
    announce("State");
    EXPECT_EQ(asked, 3);
    announce("WarningLevel");
    EXPECT_EQ(asked, 4);
    announce("IsPresent");
    EXPECT_EQ(asked, 5);
}

TEST_F(BatteryUpowerTest, a_signal_of_another_program_is_not_listened_to)
{
    percent = 80;
    start();
    daemon.signal(":1.99", "/org/freedesktop/UPower/devices/DisplayDevice",
                  "org.freedesktop.DBus.Properties", "PropertiesChanged",
                  {Value::string("x"),
                   Value::dictionary(
                           {{"Percentage", Value::variant(Value::real(1))}}),
                   Value::strings({})});
    settle();
    EXPECT_EQ(asked, 1);
}

TEST_F(BatteryUpowerTest, a_charge_that_changes_is_looked_at_again)
{
    percent = 80;
    start();
    percent = 9;
    announce("Percentage");
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_EQ(shown[0], "Battery low: 9 %");
}

TEST_F(BatteryUpowerTest, without_upower_the_plugin_reads_what_the_system_has)
{
    error = "org.freedesktop.DBus.Error.ServiceUnknown";
    start();
    EXPECT_EQ(asked, 1);
    EXPECT_EQ(host->error_of("bat"), "");
    // a signal says that UPower is there, whatever it did before
    // (the system of the test may have a battery of its own, and a warning
    // that is told already: so the charge is the one that always is news)
    error.clear();
    percent = 3;
    announce("Percentage");
    EXPECT_EQ(asked, 2);
    ASSERT_FALSE(shown.empty());
    EXPECT_EQ(shown.back(), "Battery almost empty: 3 %");
}

TEST_F(BatteryUpowerTest, the_slow_pace_is_only_while_upower_tells_the_changes)
{
    start();
    EXPECT_EQ(asked, 1);
    // UPower tells what changes: the next look is the one of safety
    EXPECT_GT(loop.timers.timeout_ms(), 60000);
}

TEST_F(BatteryUpowerTest,
       without_upower_the_checks_keep_the_pace_of_the_setting)
{
    error = "org.freedesktop.DBus.Error.ServiceUnknown";
    start();
    EXPECT_EQ(asked, 1);
    // a computer that has a bus but no UPower is looked at every `interval`
    // (30 seconds), not once in five minutes
    EXPECT_LE(loop.timers.timeout_ms(), 30000);
}

TEST_F(BatteryUpowerTest, a_lost_bus_is_given_up_and_the_system_is_read)
{
    error = "org.freedesktop.DBus.Error.Disconnected";
    start();
    EXPECT_EQ(connects, 1);
    EXPECT_EQ(asked, 1);
    EXPECT_EQ(host->error_of("bat"), "");
    // the subscription went with the bus: a signal is not heard
    announce("Percentage");
    EXPECT_EQ(asked, 1);
}

#endif // TINY_HAVE_LUA
