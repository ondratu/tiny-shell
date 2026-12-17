#include "host_fixture.h"

#include <filesystem>
#include <fstream>
#include <memory>

#include "fake_bus.h"

#ifdef TINY_HAVE_LUA

// The bluetooth plugin is Lua. Each test copies its files into a plugin of
// its own, replaces plugin.lua by a script that looks at them (the parsers of
// bluetoothctl, the icon and the window that a state gives) and waits for the
// script to say that it is done. bluetoothctl is replaced by a script that
// prints the files of tests/plugin/bluetooth/ and writes down how it was
// called.

namespace {

namespace fs = std::filesystem;

const char* const prelude = R"LUA(
local function eq(got, want, what)
    if got ~= want then
        tiny.log("FAIL " .. what .. ": got " .. tostring(got) .. ", want " .. tostring(want))
    end
end
local function yes(value, what)
    if not value then
        tiny.log("FAIL " .. what)
    end
end
local function fixture(name)
    return assert(tiny.read_file(tiny.plugin.dir .. "/fixtures/" .. name))
end
local function done()
    tiny.log("DONE")
end
)LUA";

class BluetoothTest : public HostTest {
  protected:
    void SetUp() override
    {
        source = "data/tiny-shell/plugins/bluetooth";
        if (!fs::exists(source)) {
            GTEST_SKIP() << "run from the directory of the sources";
        }
        // the computer of the test has a bus, but not the one of this test
        services.connect_bus = [](tiny::dbus::BusType, std::string& error) {
            error = "no bus here";
            return std::unique_ptr<tiny::dbus::Bus>();
        };
    }

    void copy_plugin(const fs::path& dir)
    {
        for (const auto& entry : fs::directory_iterator(source)) {
            if (entry.path().filename() != "plugin.lua") {
                fs::copy_file(entry.path(), dir / entry.path().filename(),
                              fs::copy_options::overwrite_existing);
            }
        }
        fs::create_directories(dir / "fixtures");
        for (const auto& entry :
             fs::directory_iterator("tests/plugin/bluetooth")) {
            fs::copy_file(entry.path(),
                          dir / "fixtures" / entry.path().filename(),
                          fs::copy_options::overwrite_existing);
        }
    }

    //! Runs the script in the plugin; true when it said DONE and nothing FAIL
    bool run(const std::string& body)
    {
        tree.add("bt", std::string(prelude) + body);
        copy_plugin(tree.path / "bt");
        PluginHost host(services);
        host.apply(tree.find(), config);
        const bool finished =
                loop.run_until([&] { return logged("plugin bt: DONE"); });
        for (const std::string& line : lines) {
            if (line.find("FAIL") != std::string::npos) {
                ADD_FAILURE() << line;
            }
        }
        EXPECT_EQ(host.error_of("bt"), "");
        EXPECT_TRUE(finished) << "the script did not finish";
        host.stop();
        return finished;
    }

    //! A bluetoothctl that prints the files of tests/plugin/bluetooth/ and
    //! notes how it was called in $FAKE_CALLS. $FAKE_SHOW and $FAKE_CHANGE
    //! name the files for `show` and for what changes something, $FAKE_STATUS
    //! is the exit status of a change.
    void make_program(const fs::path& bin)
    {
        fs::create_directories(bin);
        const fs::path path = bin / "bluetoothctl";
        std::ofstream(path)
                << "#!/bin/sh\n"
                   "echo \"$*\" >> \"$FAKE_CALLS\"\n"
                   "F="
                << fs::absolute("tests/plugin/bluetooth").string()
                << "\n"
                   "case \"$1\" in\n"
                   "  show) cat \"$F/${FAKE_SHOW:-show-on.txt}\" ;;\n"
                   "  devices) cat \"$F/devices-${FAKE_DEVICES:-paired}.txt\"; "
                   "exit "
                   "${FAKE_DEVICES_STATUS:-0} ;;\n"
                   "  info) cat \"$F/info-$(echo \"$2\" | tr : -).txt\" ;;\n"
                   "  *) cat \"$F/${FAKE_CHANGE:-connect-ok.txt}\"; exit "
                   "${FAKE_STATUS:-0} ;;\n"
                   "esac\n";
        fs::permissions(path, fs::perms::owner_all);
    }

    static std::string slurp(const fs::path& path)
    {
        std::ifstream in(path);
        return {std::istreambuf_iterator<char>(in),
                std::istreambuf_iterator<char>()};
    }

    fs::path source;
};

} // namespace

TEST_F(BluetoothTest, the_parsers_read_what_bluetoothctl_prints)
{
    EXPECT_TRUE(run(R"LUA(
local bluez = require("bluez")
local on = bluez.parse_show(fixture("show-on.txt"))
eq(on.powered, true, "powered")
eq(bluez.parse_show(fixture("show-off.txt")).powered, false, "off")
eq(bluez.parse_show(fixture("show-none.txt")), nil, "no controller")
eq(bluez.parse_show(fixture("show-waiting.txt")), nil, "no bluetoothd")
eq(bluez.parse_show(""), nil, "nothing")
eq(bluez.parse_show(nil), nil, "no text")

-- the colors, the notices and what is not an address are left out
local list = bluez.parse_devices(fixture("devices-paired.txt"))
eq(#list, 5, "five devices")
eq(list[1].address, "20:64:DE:19:A0:01", "the first address")
eq(list[1].name, "JBL Headphones", "the first name")
eq(list[2].name, "Mouse", "the second name")
eq(bluez.parse_devices(nil)[1], nil, "no devices")
eq(bluez.parse_devices("Device aa:bb:cc:dd:ee:ff x")[1].address, "AA:BB:CC:DD:EE:FF", "upper case")

-- Connected is the line of the device, not the one of BREDR or LE
local headset = bluez.parse_info(fixture("info-20-64-DE-19-A0-01.txt"))
eq(headset.name, "JBL Headphones", "the name")
eq(headset.icon, "audio-headset", "the icon")
eq(headset.paired, true, "paired")
eq(headset.connected, false, "BREDR.Connected is not Connected")
eq(headset.battery, nil, "no battery")
local mouse = bluez.parse_info(fixture("info-AA-BB-CC-00-00-02.txt"))
eq(mouse.name, "Mouse", "the alias wins over the name")
eq(mouse.connected, true, "connected")
eq(mouse.battery, 90, "the battery")
eq(bluez.parse_info(fixture("info-AA-BB-CC-00-00-04.txt")).paired, false, "not paired")
eq(bluez.parse_info(fixture("info-AA-BB-CC-00-00-05.txt")), nil, "not available")
eq(bluez.parse_info("Device AA:BB:CC:00:00:09 (public)\n\tAlias: a\nb\27c\n\tBattery Percentage: 0xff (255)\n").battery,
   nil, "a battery over 100 is nothing")
eq(bluez.clean("a\nb\27c"), "a?b?c", "control characters of a name")
-- a name that is empty is no name, a private escape of the terminal is cut
eq(bluez.parse_devices("Device AA:BB:CC:00:00:07 ")[1].name, nil, "an empty name")
eq(bluez.parse_info("Device AA:BB:CC:00:00:07 (public)\n\tAlias: \n\tName: Real\n").name, "Real", "an empty alias")
eq(bluez.parse_info("Device AA:BB:CC:00:00:07 (public)\n\tAlias:  \n").name, nil, "no name at all")
eq(bluez.parse_devices("\27[?2004hDevice AA:BB:CC:00:00:07 Mouse")[1].name, "Mouse", "a private escape")

yes(bluez.is_address("20:64:DE:19:A0:01"), "an address")
yes(not bluez.is_address("--help"), "not a dash")
yes(not bluez.is_address("20:64:DE:19:A0:01 x"), "not more words")
yes(not bluez.is_address(nil), "not nil")
done()
)LUA"));
}

TEST_F(BluetoothTest, the_reasons_of_a_change_that_did_not_work_are_in_words)
{
    EXPECT_TRUE(run(R"LUA(
local bluez = require("bluez")
eq(bluez.explain({ok = true, stdout = fixture("connect-ok.txt")}), nil, "it worked")
eq(bluez.explain({ok = false, stdout = fixture("connect-failed.txt")}),
   "Could not connect (is the device on and near?)", "failed")
eq(bluez.explain({ok = false, stdout = fixture("power-blocked.txt")}),
   "Bluetooth is blocked (is it off with a switch?)", "blocked")
eq(bluez.explain({ok = true, stdout = fixture("connect-failed.txt")}),
   "Could not connect (is the device on and near?)", "failed with the status 0")
-- the words are looked for in a failure only: a device may be named so
eq(bluez.explain({ok = true, stdout = "[CHG] Device AA:BB:CC:00:00:08 Blocked Speaker not available\nConnection successful\n"}),
   nil, "a name with a word of an error")
eq(bluez.explain({ok = false, timed_out = true, stdout = ""}), "It took too long", "slow")
eq(bluez.explain({ok = false, stdout = "Device AA:BB:CC:00:00:05 not available\n"}),
   "The device is not there any more", "gone")
eq(bluez.explain({ok = false, status = -1, error = "No such file or directory", stdout = ""}),
   "bluetoothctl: No such file or directory", "not started")
eq(bluez.explain({ok = false, stdout = ""}), "The change did not work", "unknown")
done()
)LUA"));
}

TEST_F(BluetoothTest, the_panel_shows_whether_it_is_on_and_the_connected_count)
{
    EXPECT_TRUE(run(R"LUA(
local view = require("view")
local off = {powered = false, devices = {}}
local none = {powered = true, devices = {{address = "A", name = "a", connected = false}}}
local two = {powered = true, devices = {{address = "A", name = "a", connected = true},
    {address = "B", name = "b", connected = true}, {address = "C", name = "c"}}}
local grey = view.panel(nil, {count = true})
eq(grey.icon, nil, "nothing to show: no icon")
eq(grey.under, "bluetooth-active", "only the dimmed icon")
eq(grey.text, "", "no text")
local p = view.panel(off, {count = true})
eq(p.icon, "bluetooth-disabled", "off icon")
eq(p.text, "", "no count when off")
p = view.panel(none, {count = true})
eq(p.icon, "bluetooth-active", "on icon")
eq(p.text, "", "nobody connected")
eq(view.panel(two, {count = true}).text, "2", "two connected")
eq(view.panel(two, {count = false}).text, "", "the count is a setting")
eq(view.panel(two).text, "", "no options")
done()
)LUA"));
}

TEST_F(BluetoothTest, the_window_lists_the_devices_around_and_a_click_pairs)
{
    EXPECT_TRUE(run(R"LUA(
local view = require("view")
local calls = {}
local ui = {busy = false, on = {
    pair = function(device) calls[#calls + 1] = "pair " .. device.address end,
}}
local state = {powered = true, discovering = true, devices = {},
    nearby = {{address = "N1", name = "Speaker", icon = "audio-headset"}, {address = "N2", name = "Watch"}}}
local window = view.popup(state, ui)
local around = window.sections[#window.sections]
eq(around.heading, "Nearby", "heading")
eq(#around.rows, 2, "rows")
eq(around.rows[1].label, "Speaker", "name")
eq(around.rows[1].value, "Pair", "what a click does")
eq(around.rows[1].icon, "audio-headphones", "icon")
around.rows[2].on_click()
eq(calls[1], "pair N2", "a click pairs the device")

-- nothing yet, while it looks; and when it has stopped
state.nearby = {}
local waiting = view.popup(state, ui).sections
eq(waiting[#waiting].rows[1].label, "Looking for devices…", "looking")
state.discovering = false
waiting = view.popup(state, ui).sections
eq(waiting[#waiting].rows[1].label, "No new devices found", "stopped")
yes(waiting[#waiting].rows[1].dim, "a note is dimmed")

-- nothing is started while a change runs
state.nearby = {{address = "N1", name = "Speaker"}}
ui.busy = true
local busy = view.popup(state, ui).sections
local row = busy[#busy].rows[1]
yes(row.dim, "dimmed")
eq(row.on_click, nil, "no click")

-- the program does not look for devices: no section, and none when off
local program = view.popup({powered = true, devices = {}}, {on = {}}).sections
for _, section in ipairs(program) do
    eq(section.heading == "Nearby", false, "no section for the program")
end
local off = view.popup({powered = false, devices = {}, nearby = {{address = "N1", name = "S"}}}, {on = {}}).sections
for _, section in ipairs(off) do
    eq(section.heading == "Nearby", false, "none while it is off")
end
done()
)LUA"));
}

TEST_F(BluetoothTest, the_window_lists_the_devices_and_has_the_switches)
{
    EXPECT_TRUE(run(R"LUA(
local view = require("view")
local bluez_clean = require("bluez").clean
local calls = {}
local ui = {on = {
    power = function(on) calls[#calls + 1] = "power " .. tostring(on) end,
    toggle = function(device) calls[#calls + 1] = "toggle " .. device.address end,
}}
local state = {powered = true, devices = {
    {address = "A1", name = "Headphones", icon = "audio-headset", connected = true, battery = 80},
    {address = "A2", name = "Phone", icon = "phone", connected = false},
    {address = "A3", name = "Mouse", icon = "input-mouse", connected = false, battery = 15},
}}
local window = view.popup(state, ui)
eq(window.title, "Bluetooth", "title")
eq(window.subtitle, "1 device connected", "subtitle")
eq(window.icon, "bluetooth-active", "icon")
local power = window.sections[1].rows[1]
eq(power.label, "Turn off", "switch")
power.on_click()
local devices = window.sections[2]
eq(devices.heading, "Devices", "heading")
eq(#devices.rows, 3, "rows")
local headphones = devices.rows[1]
eq(headphones.label, "Headphones", "name")
eq(headphones.value, "Connected · 80 %", "value of a connected device")
eq(headphones.icon, "audio-headphones", "icon of headphones")
yes(headphones.marked, "connected is marked")
eq(devices.rows[2].icon, "bluetooth-active", "an icon that is not known")
local long = view.popup({powered = true, devices = {{address = "B1", name = string.rep("é", 60)}}}, ui)
eq(utf8.len(long.sections[2].rows[1].label), 41, "a long name is cut after 40 characters and a dot")
eq(devices.rows[2].value, "", "nothing to say")
eq(view.shorten("abc", 5), "abc", "a short name stays")
eq(view.shorten("abcdef", 5), "abcde…", "a long name is cut")
eq(view.shorten("ab\255\255\255\255", 5), "ab\255\255\255…", "bytes that are not text are cut by bytes")
eq(bluez_clean("ab\255c"), "ab?c", "bytes that are not text are not kept")
eq(devices.rows[3].value, "15 %", "the battery of a device that is not connected")
yes(not devices.rows[3].marked, "not marked")
devices.rows[2].on_click()
eq(table.concat(calls, ","), "power false,toggle A2", "the clicks")

-- an icon that the shell lacks is replaced
local plain = view.popup(state, ui, function(name) return name ~= "audio-headphones" end)
eq(plain.sections[2].rows[1].icon, "bluetooth-active", "no icon of headphones")

-- two devices: the subtitle counts
state.devices[2].connected = true
eq(view.popup(state, ui).subtitle, "2 devices connected", "plural")
state.devices[1].connected, state.devices[2].connected = false, false
eq(view.popup(state, ui).subtitle, "On", "nobody connected")

-- while a change runs nothing can be clicked
ui.busy, ui.message = true, "Connecting to Phone…"
window = view.popup(state, ui)
eq(window.sections[1].rows[1].label, "Connecting to Phone…", "the message first")
eq(window.sections[2].rows[1].on_click, nil, "the switch waits")
yes(window.sections[2].rows[1].dim, "the switch is dim")
eq(window.sections[3].rows[1].on_click, nil, "a device waits")
ui.busy, ui.message = false, nil

-- off: only the switch
window = view.popup({powered = false, devices = {}}, ui)
eq(window.subtitle, "Off", "off")
eq(window.icon, "bluetooth-disabled", "off icon")
eq(#window.sections, 1, "only the switch")
eq(window.sections[1].rows[1].label, "Turn on", "turn on")
window.sections[1].rows[1].on_click()
eq(calls[#calls], "power true", "turn on is asked")

-- on without a device
window = view.popup({powered = true, devices = {}}, ui)
eq(window.sections[2].rows[1].label, "No paired devices", "no devices")
yes(window.sections[2].rows[1].dim, "nothing to do on it")

-- no controller
window = view.popup(nil, ui)
eq(window.subtitle, "Not Available", "nothing to show")
eq(window.sections[1].rows[1].label, "Bluetooth is not available", "said")
ui.reason = "There is no Bluetooth controller"
window = view.popup(nil, ui)
eq(window.sections[1].rows[1].label, "There is no Bluetooth controller", "the reason")
ui.reason = nil
done()
)LUA"));
}

TEST_F(BluetoothTest,
       the_state_is_read_from_the_controller_and_its_paired_devices)
{
    const fs::path root = tree.path / "fake";
    make_program(root / "bin");
    const fs::path calls = root / "calls.txt";
    const EnvVar path("PATH", (root / "bin").string() + ":" + getenv("PATH"));
    const EnvVar log("FAKE_CALLS", calls.string());
    EXPECT_TRUE(run(R"LUA(
local bluez = require("bluez")
bluez.read(function(state)
    yes(state, "there is a state")
    eq(state.powered, true, "powered")
    -- the phone is not paired and the last one is gone; the connected one is first
    eq(#state.devices, 3, "three devices")
    eq(state.devices[1].name, "Mouse", "connected first")
    eq(state.devices[1].battery, 90, "its battery")
    eq(state.devices[1].connected, true, "connected")
    eq(state.devices[2].name, "JBL Headphones", "then by the name (case)")
    eq(state.devices[3].name, "Old Keyboard", "the last")
    eq(state.devices[3].address, "AA:BB:CC:00:00:03", "its address")
    done()
end)
)LUA"));
    const std::string written = slurp(calls);
    EXPECT_NE(written.find("show\n"), std::string::npos) << written;
    EXPECT_NE(written.find("devices Paired\n"), std::string::npos) << written;
    EXPECT_NE(written.find("info 20:64:DE:19:A0:01\n"), std::string::npos)
            << written;
    // a line that is not an address is never given to the program
    EXPECT_EQ(written.find("not-an-address"), std::string::npos) << written;
}

TEST_F(BluetoothTest, a_controller_that_is_off_or_missing_is_told_so)
{
    const fs::path root = tree.path / "fake";
    make_program(root / "bin");
    const fs::path calls = root / "calls.txt";
    const EnvVar path("PATH", (root / "bin").string() + ":" + getenv("PATH"));
    const EnvVar log("FAKE_CALLS", calls.string());
    {
        const EnvVar off("FAKE_SHOW", "show-off.txt");
        EXPECT_TRUE(run(R"LUA(
require("bluez").read(function(state)
    eq(state.powered, false, "off")
    eq(#state.devices, 0, "no devices are asked for")
    done()
end)
)LUA"));
        // nothing is asked of a controller that is off
        EXPECT_EQ(slurp(calls).find("devices"), std::string::npos);
    }
    lines.clear();
    {
        const EnvVar waiting("FAKE_SHOW", "show-waiting.txt");
        EXPECT_TRUE(run(R"LUA(
require("bluez").read(function(state, reason)
    eq(state, nil, "no service")
    eq(reason, "The Bluetooth service (bluetoothd) does not answer", "the reason")
    done()
end)
)LUA"));
    }
    lines.clear();
    {
        const EnvVar none("FAKE_SHOW", "show-none.txt");
        EXPECT_TRUE(run(R"LUA(
require("bluez").read(function(state, reason)
    eq(state, nil, "no controller")
    eq(reason, "There is no Bluetooth controller", "the reason")
    done()
end)
)LUA"));
    }
}

TEST_F(BluetoothTest, devices_with_the_same_name_keep_their_order)
{
    const fs::path root = tree.path / "fake";
    make_program(root / "bin");
    const fs::path calls = root / "calls.txt";
    const EnvVar path("PATH", (root / "bin").string() + ":" + getenv("PATH"));
    const EnvVar log("FAKE_CALLS", calls.string());
    const EnvVar twins("FAKE_DEVICES", "twins");
    EXPECT_TRUE(run(R"LUA(
require("bluez").read(function(state)
    eq(#state.devices, 2, "two devices")
    eq(state.devices[1].address, "AA:BB:CC:00:00:06", "by the address")
    eq(state.devices[2].address, "AA:BB:CC:00:00:07", "then the next")
    done()
end)
)LUA"));
}

TEST_F(BluetoothTest, a_list_of_devices_that_failed_is_not_an_empty_list)
{
    const fs::path root = tree.path / "fake";
    make_program(root / "bin");
    const fs::path calls = root / "calls.txt";
    const EnvVar path("PATH", (root / "bin").string() + ":" + getenv("PATH"));
    const EnvVar log("FAKE_CALLS", calls.string());
    const EnvVar status("FAKE_DEVICES_STATUS", "1");
    EXPECT_TRUE(run(R"LUA(
require("bluez").read(function(state, reason)
    eq(state, nil, "no state")
    eq(reason, "bluetoothctl did not list the devices", "the reason")
    done()
end)
)LUA"));
}

TEST_F(BluetoothTest, the_changes_are_commands_with_an_address_that_is_checked)
{
    const fs::path root = tree.path / "fake";
    make_program(root / "bin");
    const fs::path calls = root / "calls.txt";
    const EnvVar path("PATH", (root / "bin").string() + ":" + getenv("PATH"));
    const EnvVar log("FAKE_CALLS", calls.string());
    EXPECT_TRUE(run(R"LUA(
local bluez = require("bluez")
bluez.power(true, function(p1)
    eq(p1, nil, "power on")
    bluez.power(false, function(p2)
        eq(p2, nil, "power off")
        bluez.connect("20:64:DE:19:A0:01", function(p3)
            eq(p3, nil, "connect")
            bluez.disconnect("20:64:DE:19:A0:01", function(p4)
                eq(p4, nil, "disconnect")
                bluez.connect("--help", function(p5)
                    eq(p5, "Not an address of a device", "a dash")
                    bluez.disconnect("x", function(p6)
                        eq(p6, "Not an address of a device", "not an address")
                        done()
                    end)
                end)
            end)
        end)
    end)
end)
)LUA"));
    const std::string written = slurp(calls);
    for (const std::string wanted :
         {"power on\n", "power off\n", "connect 20:64:DE:19:A0:01\n",
          "disconnect 20:64:DE:19:A0:01\n"}) {
        EXPECT_NE(written.find(wanted), std::string::npos) << wanted << "\nin\n"
                                                           << written;
    }
    EXPECT_EQ(written.find("--help"), std::string::npos) << written;
}

TEST_F(BluetoothTest, a_change_that_failed_says_why)
{
    const fs::path root = tree.path / "fake";
    make_program(root / "bin");
    const fs::path calls = root / "calls.txt";
    const EnvVar path("PATH", (root / "bin").string() + ":" + getenv("PATH"));
    const EnvVar log("FAKE_CALLS", calls.string());
    const EnvVar status("FAKE_STATUS", "1");
    const EnvVar change("FAKE_CHANGE", "connect-failed.txt");
    EXPECT_TRUE(run(R"LUA(
require("bluez").connect("20:64:DE:19:A0:01", function(problem)
    eq(problem, "Could not connect (is the device on and near?)", "the reason")
    done()
end)
)LUA"));
}

TEST_F(BluetoothTest, the_plugin_shows_a_button_and_looks_at_the_controller)
{
    const fs::path root = tree.path / "fake";
    make_program(root / "bin");
    const fs::path calls = root / "calls.txt";
    const EnvVar path("PATH", (root / "bin").string() + ":" + getenv("PATH"));
    const EnvVar log("FAKE_CALLS", calls.string());
    // plugin.lua itself, with bluetoothctl replaced
    tree.add("bt", "tiny.log('replaced below')");
    for (const auto& entry : fs::directory_iterator(source)) {
        fs::copy_file(entry.path(), tree.path / "bt" / entry.path().filename(),
                      fs::copy_options::overwrite_existing);
    }
    const size_t before = panel_children();
    {
        PluginHost host(services);
        host.apply(tree.find(), config);
        EXPECT_TRUE(loop.run_until([&] { return panel_children() > before; }));
        EXPECT_EQ(host.error_of("bt"), "");
        host.stop();
    }
    EXPECT_NE(slurp(calls).find("devices Paired\n"), std::string::npos);
    for (const std::string& line : lines) {
        EXPECT_EQ(line.find("attempt to"), std::string::npos) << line;
        EXPECT_EQ(line.find("stack traceback"), std::string::npos) << line;
    }
    EXPECT_EQ(panel_children(), before); // stopped: the button is gone
}

TEST_F(BluetoothTest, without_a_controller_the_button_is_grey)
{
    const fs::path root = tree.path / "fake";
    make_program(root / "bin");
    const fs::path calls = root / "calls.txt";
    const EnvVar path("PATH", (root / "bin").string() + ":" + getenv("PATH"));
    const EnvVar log("FAKE_CALLS", calls.string());
    const EnvVar none("FAKE_SHOW", "show-none.txt");
    tree.add("bt", "tiny.log('replaced below')");
    for (const auto& entry : fs::directory_iterator(source)) {
        fs::copy_file(entry.path(), tree.path / "bt" / entry.path().filename(),
                      fs::copy_options::overwrite_existing);
    }
    const size_t before = panel_children();
    PluginHost host(services);
    host.apply(tree.find(), config);
    // the button is there, so it is seen that the plugin runs
    EXPECT_TRUE(loop.run_until([&] { return panel_children() > before; }));
    EXPECT_NE(slurp(calls).find("show\n"), std::string::npos);
    EXPECT_EQ(host.error_of("bt"), "");
    host.stop();
}

TEST_F(BluetoothTest,
       without_bluetoothctl_the_button_is_grey_and_the_log_says_why)
{
    const fs::path empty = tree.path / "nobin";
    fs::create_directories(empty);
    const EnvVar path("PATH", empty.string());
    tree.add("bt", "tiny.log('replaced below')");
    for (const auto& entry : fs::directory_iterator(source)) {
        fs::copy_file(entry.path(), tree.path / "bt" / entry.path().filename(),
                      fs::copy_options::overwrite_existing);
    }
    const size_t before = panel_children();
    PluginHost host(services);
    host.apply(tree.find(), config);
    EXPECT_TRUE(loop.run_until([&] { return panel_children() > before; }));
    EXPECT_TRUE(logged("bluetoothctl (BlueZ) is not installed"));
    EXPECT_EQ(host.error_of("bt"), "");
    host.stop();
}

TEST_F(BluetoothTest,
       a_click_on_the_grey_button_opens_the_window_with_the_reason)
{
    const fs::path empty = tree.path / "nobin";
    fs::create_directories(empty);
    const EnvVar path("PATH", empty.string());
    tree.add("bt", "tiny.log('replaced below')");
    for (const auto& entry : fs::directory_iterator(source)) {
        fs::copy_file(entry.path(), tree.path / "bt" / entry.path().filename(),
                      fs::copy_options::overwrite_existing);
    }
    const auto before = children_of(panel.get_window());
    PluginHost host(services);
    host.apply(tree.find(), config);
    const auto after = children_of(panel.get_window());
    ASSERT_EQ(after.size(), before.size() + 1);
    XEvent release = make_event(ButtonRelease);
    release.xbutton.button = Button1;
    send(after.back(), make_event(EnterNotify));
    send(after.back(), release);
    // nothing is asked of a program that is not there, so the window stays
    loop.run_until([&] { return false; }, 300ms);
    EXPECT_EQ(host.error_of("bt"), "");
    for (const std::string& line : lines) {
        EXPECT_EQ(line.find("attempt to"), std::string::npos) << line;
    }
    host.stop();
}

namespace {

using tiny::dbus::Bus;
using tiny::dbus::BusType;
using tiny::dbus::Message;
using tiny::dbus::Value;

//! The properties of an interface, the way BlueZ sends them: variants
using Props = std::vector<std::pair<std::string, Value>>;

Value variant_of(Value value)
{
    return Value::variant(std::move(value));
}

//! The bluetooth plugin on a bus without a daemon that plays BlueZ
class BluetoothBusTest : public BluetoothTest {
  protected:
    void SetUp() override
    {
        BluetoothTest::SetUp();
        services.connect_bus = [this](BusType,
                                      std::string&) -> std::unique_ptr<Bus> {
            ++connects;
            return daemon.connect(loop.timers);
        };
        daemon.set_owner("org.bluez", ":1.9");
        daemon.on("GetManagedObjects", [this](const Message& call) {
            ++reads;
            if (!error.empty()) {
                return std::optional<Message>(
                        Message::error_to(call, error, "text"));
            }
            return std::optional<Message>(Message::reply_to(call, {managed()}));
        });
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

    //! Runs the script in the plugin, the bus is the one of the test
    bool run_on_bus(const std::string& body)
    {
        tree.add("bt", std::string(prelude) + body);
        copy_plugin(tree.path / "bt");
        PluginHost script_host(services);
        script_host.apply(tree.find(), config);
        const bool finished = loop.run_until(
                [&] {
                    daemon.pump();
                    return logged("plugin bt: DONE");
                },
                3s);
        for (const std::string& line : lines) {
            if (line.find("FAIL") != std::string::npos) {
                ADD_FAILURE() << line;
            }
        }
        EXPECT_EQ(script_host.error_of("bt"), "");
        EXPECT_TRUE(finished) << "the script did not finish";
        script_host.stop();
        return finished;
    }

    //! The whole plugin, as the shell runs it; `extra` is Lua that is added to
    //! the end of it (it sees the state of the plugin, as a click would)
    void start_plugin(const std::string& extra = "")
    {
        tree.add("bt", "tiny.log('replaced below')");
        for (const auto& entry : fs::directory_iterator(source)) {
            fs::copy_file(entry.path(),
                          tree.path / "bt" / entry.path().filename(),
                          fs::copy_options::overwrite_existing);
        }
        if (!extra.empty()) {
            std::ofstream(tree.path / "bt" / "plugin.lua", std::ios::app)
                    << "\n"
                    << extra;
        }
        before = panel_children();
        host = std::make_unique<PluginHost>(services);
        host->apply(tree.find(), config);
        EXPECT_EQ(host->error_of("bt"), "");
        settle();
    }

    //! An interface of an object that BlueZ keeps
    static std::pair<std::string, Value> iface(const std::string& name,
                                               Props props)
    {
        std::vector<std::pair<std::string, Value>> items;
        for (auto& [key, value] : props) {
            items.emplace_back(key, variant_of(std::move(value)));
        }
        return {name, Value::dictionary(std::move(items))};
    }

    //! What `GetManagedObjects` says
    Value managed() const
    {
        std::vector<std::pair<std::string, Value>> all;
        all.reserve(objects.size());
        for (const auto& [path, interfaces] : objects) {
            all.emplace_back(path, Value::dictionary(interfaces));
        }
        return Value::dictionary(std::move(all));
    }

    void add_adapter(bool powered = true, bool discovering = false)
    {
        objects["/org/bluez/hci0"] = {
                iface("org.bluez.Adapter1",
                      {{"Powered", Value::boolean(powered)},
                       {"Discovering", Value::boolean(discovering)}})};
    }

    void add_device(const std::string& address, const std::string& name,
                    bool paired, bool connected = false,
                    std::optional<int> battery = std::nullopt,
                    std::optional<int> rssi = std::nullopt)
    {
        std::string path = "/org/bluez/hci0/dev_" + address;
        std::replace(path.begin(), path.end(), ':', '_');
        std::vector<std::pair<std::string, Value>> interfaces;
        Props props{{"Address", Value::string(address)},
                    {"Adapter", Value::object_path("/org/bluez/hci0")},
                    {"Paired", Value::boolean(paired)},
                    {"Connected", Value::boolean(connected)},
                    {"Icon", Value::string("audio-headset")}};
        if (!name.empty()) {
            props.emplace_back("Alias", Value::string(name));
            props.emplace_back("Name", Value::string(name));
        }
        if (rssi) {
            props.emplace_back("RSSI",
                               Value::int16(static_cast<int16_t>(*rssi)));
        }
        interfaces.push_back(iface("org.bluez.Device1", props));
        if (battery) {
            interfaces.push_back(
                    iface("org.bluez.Battery1",
                          {{"Percentage",
                            Value::byte(static_cast<uint8_t>(*battery))}}));
        }
        objects[path] = std::move(interfaces);
    }

    //! A signal of BlueZ about an object
    void changed(const std::string& interface, const std::string& key)
    {
        daemon.signal(":1.9", "/org/bluez/hci0",
                      "org.freedesktop.DBus.Properties", "PropertiesChanged",
                      {Value::string(interface),
                       Value::dictionary({{key, variant_of(Value::real(1))}}),
                       Value::strings({})});
        settle(400ms);
    }

    FakeDaemon daemon;
    std::map<std::string, std::vector<std::pair<std::string, Value>>> objects;
    std::string error;
    int connects = 0;
    int reads = 0;
    size_t before = 0;
    std::unique_ptr<PluginHost> host; //!< first to go: it uses the bus
};

} // namespace

TEST_F(BluetoothBusTest, the_state_is_made_from_the_objects_of_bluez)
{
    EXPECT_TRUE(run(R"LUA(
local dbus = require("bluez_dbus")
local function device(address, name, paired, connected, battery, rssi)
    local d = {["org.bluez.Device1"] = {Address = address, Alias = name, Name = name, Paired = paired,
        Connected = connected, Adapter = "/org/bluez/hci0", Icon = "input-mouse", RSSI = rssi}}
    if battery then d["org.bluez.Battery1"] = {Percentage = battery} end
    return d
end
local state = dbus.build({
    ["/"] = {},
    ["/org/bluez"] = {["org.bluez.AgentManager1"] = {}},
    ["/org/bluez/hci0"] = {["org.bluez.Adapter1"] = {Powered = true, Discovering = true}},
    ["/org/bluez/hci0/dev_1"] = device("20:64:de:19:a0:01", "Mouse", true, false),
    ["/org/bluez/hci0/dev_2"] = device("AA:BB:CC:00:00:02", "Headset", true, true, 80),
    ["/org/bluez/hci0/dev_3"] = device("AA:BB:CC:00:00:03", "Speaker", false, false, nil, -70),
    ["/org/bluez/hci0/dev_4"] = device("AA:BB:CC:00:00:04", "Watch", false, false, nil, -50),
    ["/org/bluez/hci0/dev_5"] = device("AA:BB:CC:00:00:05", nil, false, false, nil, -30),
    ["/org/bluez/hci1/dev_6"] = {["org.bluez.Device1"] = {Address = "AA:BB:CC:00:00:06", Alias = "Other",
        Name = "Other", Paired = true, Adapter = "/org/bluez/hci1"}},
})
eq(state.powered, true, "powered")
eq(state.discovering, true, "discovering")
eq(state.adapter, "/org/bluez/hci0", "the controller")
eq(#state.devices, 2, "the paired devices of this controller")
eq(state.devices[1].name, "Headset", "the connected one first")
eq(state.devices[1].battery, 80, "its battery")
eq(state.devices[1].connected, true, "connected")
eq(state.devices[2].address, "20:64:DE:19:A0:01", "the address is upper case")
eq(state.devices[2].icon, "input-mouse", "the icon")
eq(#state.nearby, 2, "the devices around that have a name")
eq(state.nearby[1].name, "Watch", "the strongest first")
eq(state.nearby[2].name, "Speaker", "then the weaker")
done()
)LUA"));
}

TEST_F(BluetoothBusTest,
       a_controller_that_is_off_has_no_devices_and_none_is_no_state)
{
    EXPECT_TRUE(run(R"LUA(
local dbus = require("bluez_dbus")
local off = dbus.build({["/org/bluez/hci0"] = {["org.bluez.Adapter1"] = {Powered = false}}})
eq(off.powered, false, "off")
eq(#off.devices, 0, "no devices")
eq(#off.nearby, 0, "none around")
local none, why = dbus.build({["/org/bluez"] = {}})
eq(none, nil, "no controller")
eq(why, "There is no Bluetooth controller", "the reason")
eq((dbus.build({})), nil, "no objects")
-- the first controller by the path, whatever the order
local two = dbus.build({["/org/bluez/hci1"] = {["org.bluez.Adapter1"] = {Powered = false}},
                        ["/org/bluez/hci0"] = {["org.bluez.Adapter1"] = {Powered = true}}})
eq(two.adapter, "/org/bluez/hci0", "hci0")
done()
)LUA"));
}

TEST_F(BluetoothBusTest, what_bluez_sends_that_is_not_right_is_left_out)
{
    EXPECT_TRUE(run(R"LUA(
local dbus = require("bluez_dbus")
local state = dbus.build({
    ["/org/bluez/hci0"] = {["org.bluez.Adapter1"] = {Powered = true}},
    ["/org/bluez/hci0/dev_1"] = {["org.bluez.Device1"] = {Address = "not an address", Name = "A", Paired = true,
        Adapter = "/org/bluez/hci0"}},
    ["/org/bluez/hci0/dev_2"] = {["org.bluez.Device1"] = {Address = "AA:BB:CC:00:00:02", Name = "B\1\2c",
        Paired = true, Adapter = "/org/bluez/hci0"}, ["org.bluez.Battery1"] = {Percentage = 300}},
    ["/org/bluez/hci0/dev_3"] = {["org.bluez.Device1"] = {Paired = true, Adapter = "/org/bluez/hci0"}},
    ["/org/bluez/hci0/dev_4"] = "text",
    ["/org/bluez/hci0/dev_5"] = {["org.bluez.Device1"] = "text"},
})
eq(#state.devices, 1, "one device is right")
eq(state.devices[1].name, "B??c", "the control characters are gone")
eq(state.devices[1].battery, nil, "a battery above 100 is not believed")
done()
)LUA"));
}

TEST_F(BluetoothBusTest, the_lists_of_devices_are_limited)
{
    EXPECT_TRUE(run(R"LUA(
local dbus = require("bluez_dbus")
local objects = {["/org/bluez/hci0"] = {["org.bluez.Adapter1"] = {Powered = true}}}
for i = 1, 45 do
    local address = string.format("AA:BB:CC:00:%02X:%02X", i, i)
    objects["/org/bluez/hci0/dev_" .. i] = {["org.bluez.Device1"] = {Address = address, Alias = "D" .. i,
        Name = "D" .. i, Paired = i <= 25, Adapter = "/org/bluez/hci0", RSSI = -i}}
end
local state = dbus.build(objects)
eq(#state.devices, 20, "paired devices")
eq(#state.nearby, 10, "devices around")
eq(state.nearby[1].name, "D26", "the strongest")
done()
)LUA"));
}

TEST_F(BluetoothBusTest, the_reasons_of_a_change_that_did_not_work_are_in_words)
{
    EXPECT_TRUE(run(R"LUA(
local explain = require("bluez_dbus").explain
local function why(error, message, what)
    return explain({ok = false, error = error, message = message}, what)
end
eq(explain({ok = true}), nil, "it worked")
eq(why("org.freedesktop.DBus.Error.NoReply"), "It took too long", "timeout")
eq(why("org.freedesktop.DBus.Error.Disconnected"), "The connection to the Bluetooth service is lost", "lost")
eq(why("org.freedesktop.DBus.Error.ServiceUnknown"), "The Bluetooth service (bluetoothd) does not answer", "no service")
eq(why("org.freedesktop.DBus.Error.AccessDenied"), "Not allowed to use Bluetooth", "policy")
eq(why("org.bluez.Error.Failed", "Blocked through rfkill"), "Bluetooth is blocked (is it off with a switch?)", "rfkill")
eq(why("org.bluez.Error.Blocked"), "Bluetooth is blocked (is it off with a switch?)", "blocked")
eq(why("org.freedesktop.DBus.Error.UnknownObject"), "The device is not there any more", "gone")
eq(why("org.bluez.Error.DoesNotExist"), "The device is not there any more", "does not exist")
eq(why("org.bluez.Error.InProgress"), "The device is busy, try again", "busy")
eq(why("org.bluez.Error.AuthenticationTimeout"), "The device did not answer in time", "pairing timeout")
eq(why("org.bluez.Error.AuthenticationFailed"), "The device did not accept the pairing", "pairing failed")
eq(why("org.bluez.Error.Failed", "x", "Could not connect"), "Could not connect", "what it was")
eq(why("org.bluez.Error.Failed"), "The change did not work", "the rest")
done()
)LUA"));
}

TEST_F(BluetoothBusTest, a_look_reads_the_objects_of_bluez)
{
    add_adapter();
    add_device("AA:BB:CC:00:00:02", "Headset", true, true, 55);
    EXPECT_TRUE(run_on_bus(R"LUA(
local remote = require("bluez_dbus").new(tiny.dbus.system())
remote.read(function(state, reason, lost)
    eq(reason, nil, "no reason")
    eq(state.powered, true, "powered")
    eq(state.devices[1].name, "Headset", "the device")
    eq(state.devices[1].battery, 55, "its battery")
    done()
end)
)LUA"));
    EXPECT_EQ(daemon.sent_of("GetManagedObjects").size(), 1u);
}

TEST_F(BluetoothBusTest, a_look_that_fails_says_why_and_whether_the_bus_is_lost)
{
    error = "org.freedesktop.DBus.Error.ServiceUnknown";
    EXPECT_TRUE(run_on_bus(R"LUA(
local remote = require("bluez_dbus").new(tiny.dbus.system())
remote.read(function(state, reason, lost)
    eq(state, nil, "no state")
    eq(reason, "The Bluetooth service (bluetoothd) does not answer", "the reason")
    eq(lost, nil, "the bus is there")
    done()
end)
)LUA"));
    error = "org.freedesktop.DBus.Error.Disconnected";
    lines.clear();
    EXPECT_TRUE(run_on_bus(R"LUA(
local remote = require("bluez_dbus").new(tiny.dbus.system())
remote.read(function(state, reason, lost)
    eq(lost, true, "the bus is lost")
    done()
end)
)LUA"));
    error = "org.freedesktop.DBus.Error.AccessDenied";
    lines.clear();
    EXPECT_TRUE(run_on_bus(R"LUA(
local remote = require("bluez_dbus").new(tiny.dbus.system())
remote.read(function(state, reason)
    eq(reason, "Not allowed to use Bluetooth", "the policy")
    done()
end)
)LUA"));
}

TEST_F(BluetoothBusTest, a_service_that_is_stopped_is_not_started_by_the_look)
{
    add_adapter();
    daemon.set_owner("org.bluez", "");
    EXPECT_TRUE(run_on_bus(R"LUA(
local remote = require("bluez_dbus").new(tiny.dbus.system())
remote.read(function(state, reason, lost)
    eq(state, nil, "no state")
    eq(reason, "The Bluetooth service (bluetoothd) is not running", "the reason")
    eq(lost, nil, "the bus is there")
    done()
end)
)LUA"));
    // a call to the name would make the bus start the service
    EXPECT_TRUE(daemon.sent_of("GetManagedObjects").empty());
}

TEST_F(BluetoothBusTest, no_controller_is_told_and_nothing_is_changed)
{
    EXPECT_TRUE(run_on_bus(R"LUA(
local remote = require("bluez_dbus").new(tiny.dbus.system())
-- nothing was read yet: there is no controller to name
remote.power(true, function(problem)
    eq(problem, "There is no Bluetooth controller", "power")
    remote.connect("AA:BB:CC:00:00:02", function(problem2)
        eq(problem2, "There is no Bluetooth controller", "connect")
        remote.discover(true, function(problem3)
            eq(problem3, "There is no Bluetooth controller", "discover")
            done()
        end)
    end)
end)
)LUA"));
    EXPECT_TRUE(daemon.sent_of("Set").empty());
    EXPECT_TRUE(daemon.sent_of("Connect").empty());
}

TEST_F(BluetoothBusTest,
       the_changes_are_calls_of_the_objects_with_an_address_that_is_checked)
{
    add_adapter();
    add_device("AA:BB:CC:00:00:02", "Headset", true);
    daemon.answer("Set", {});
    daemon.answer("Connect", {});
    daemon.answer("Disconnect", {});
    EXPECT_TRUE(run_on_bus(R"LUA(
local remote = require("bluez_dbus").new(tiny.dbus.system())
remote.read(function()
    remote.power(false, function(problem)
        eq(problem, nil, "power")
        remote.connect("aa:bb:cc:00:00:02", function(problem2)
            eq(problem2, nil, "connect")
            remote.disconnect("AA:BB:CC:00:00:02", function(problem3)
                eq(problem3, nil, "disconnect")
                remote.connect("AA:BB:CC:00:00:02; reboot", function(problem4)
                    eq(problem4, "Not an address of a device", "a text is not an address")
                    done()
                end)
            end)
        end)
    end)
end)
)LUA"));
    const auto set = daemon.sent_of("Set");
    ASSERT_EQ(set.size(), 1u);
    EXPECT_EQ(set[0].path, "/org/bluez/hci0");
    EXPECT_EQ(set[0].arg(0).as_string(), "org.bluez.Adapter1");
    EXPECT_EQ(set[0].arg(1).as_string(), "Powered");
    EXPECT_FALSE(set[0].arg(2).as_bool(true));
    const auto connect = daemon.sent_of("Connect");
    ASSERT_EQ(connect.size(), 1u);
    EXPECT_EQ(connect[0].path, "/org/bluez/hci0/dev_AA_BB_CC_00_00_02");
    EXPECT_EQ(connect[0].destination, "org.bluez");
    ASSERT_EQ(daemon.sent_of("Disconnect").size(), 1u);
}

TEST_F(BluetoothBusTest,
       a_change_that_failed_says_why_and_connected_already_is_not_a_problem)
{
    add_adapter();
    add_device("AA:BB:CC:00:00:02", "Headset", true);
    daemon.fail("Set", "org.bluez.Error.Failed", "Blocked through rfkill");
    daemon.fail("Connect", "org.bluez.Error.AlreadyConnected", "x");
    daemon.fail("Disconnect", "org.bluez.Error.NotConnected", "x");
    EXPECT_TRUE(run_on_bus(R"LUA(
local remote = require("bluez_dbus").new(tiny.dbus.system())
remote.read(function()
    remote.power(true, function(problem)
        eq(problem, "Bluetooth is blocked (is it off with a switch?)", "power")
        remote.connect("AA:BB:CC:00:00:02", function(problem2)
            eq(problem2, nil, "already connected")
            remote.disconnect("AA:BB:CC:00:00:02", function(problem3)
                eq(problem3, "The change did not work", "the rest")
                done()
            end)
        end)
    end)
end)
)LUA"));
}

TEST_F(BluetoothBusTest, the_controller_looks_for_devices_when_asked)
{
    add_adapter();
    daemon.answer("StartDiscovery", {});
    daemon.fail("StopDiscovery", "org.bluez.Error.Failed",
                "No discovery started");
    EXPECT_TRUE(run_on_bus(R"LUA(
local remote = require("bluez_dbus").new(tiny.dbus.system())
remote.read(function()
    remote.discover(true, function(problem)
        eq(problem, nil, "start")
        remote.discover(false, function(problem2)
            eq(problem2, nil, "stop when it was not on is nothing")
            done()
        end)
    end)
end)
)LUA"));
    ASSERT_EQ(daemon.sent_of("StartDiscovery").size(), 1u);
    EXPECT_EQ(daemon.sent_of("StartDiscovery")[0].path, "/org/bluez/hci0");
    EXPECT_EQ(daemon.sent_of("StopDiscovery").size(), 1u);
}

TEST_F(BluetoothBusTest, only_what_is_shown_is_heard)
{
    add_adapter();
    tree.add("bt", std::string(prelude) + R"LUA(
local remote = require("bluez_dbus").new(tiny.dbus.system())
count = 0
handle = remote.watch(function() count = count + 1 end)
tiny.every(20, function() tiny.log("COUNT " .. count) end)
)LUA");
    copy_plugin(tree.path / "bt");
    PluginHost script_host(services);
    script_host.apply(tree.find(), config);
    settle();
    const auto heard = [&](int count) {
        return logged("COUNT " + std::to_string(count));
    };
    const auto signal = [&](const std::string& interface,
                            const std::string& key) {
        daemon.signal(":1.9", "/org/bluez/hci0/dev_X",
                      "org.freedesktop.DBus.Properties", "PropertiesChanged",
                      {Value::string(interface),
                       Value::dictionary({{key, variant_of(Value::real(1))}}),
                       Value::strings({})});
        settle(60ms);
    };
    signal("org.bluez.Device1", "RSSI");
    signal("org.bluez.Device1", "TxPower");
    signal("org.bluez.MediaPlayer1", "Connected");
    EXPECT_TRUE(heard(0));
    EXPECT_FALSE(heard(1));
    signal("org.bluez.Device1", "Connected");
    EXPECT_TRUE(heard(1));
    signal("org.bluez.Adapter1", "Discovering");
    signal("org.bluez.Battery1", "Percentage");
    EXPECT_TRUE(heard(3));
    // a device is new, or gone
    daemon.signal(":1.9", "/", "org.freedesktop.DBus.ObjectManager",
                  "InterfacesAdded",
                  {Value::object_path("/x"), Value::dictionary({})});
    daemon.signal(":1.9", "/", "org.freedesktop.DBus.ObjectManager",
                  "InterfacesRemoved",
                  {Value::object_path("/x"), Value::strings({})});
    settle(60ms);
    EXPECT_TRUE(heard(5));
    // bluetoothd ends and begins
    daemon.set_owner("org.bluez", "");
    settle(60ms);
    EXPECT_TRUE(heard(6));
    // another program is not heard
    daemon.signal(
            ":1.66", "/org/bluez/hci0", "org.freedesktop.DBus.Properties",
            "PropertiesChanged",
            {Value::string("org.bluez.Device1"),
             Value::dictionary({{"Connected", variant_of(Value::real(1))}}),
             Value::strings({})});
    settle(60ms);
    EXPECT_FALSE(heard(7));
    script_host.stop();
}

namespace {

//! The pairing of a device, the way BlueZ asks the agent
class BluetoothPairTest : public BluetoothBusTest {
  protected:
    static constexpr const char* device =
            "/org/bluez/hci0/dev_AA_BB_CC_00_00_03";
    static constexpr const char* agent = "/org/tinyshell/BluetoothAgent";

    void SetUp() override
    {
        BluetoothBusTest::SetUp();
        add_adapter();
        add_device("AA:BB:CC:00:00:03", "Speaker", false, false, std::nullopt,
                   -60);
        daemon.answer("RegisterAgent", {});
        daemon.answer("UnregisterAgent", {});
        daemon.answer("Set", {});
        daemon.answer("Connect", {});
        daemon.ignore("Pair"); // BlueZ answers when the pairing is over
    }

    //! Starts a script that pairs the device, and waits for the Pair call
    void pair(const std::string& address = "AA:BB:CC:00:00:03")
    {
        tree.add("bt", std::string(prelude) + R"LUA(
local remote = require("bluez_dbus").new(tiny.dbus.system())
remote.read(function()
    remote.pair(")LUA" + address +
                               R"LUA(", function(problem)
        tiny.log("RESULT " .. tostring(problem))
    end)
end)
)LUA");
        copy_plugin(tree.path / "bt");
        script_host = std::make_unique<PluginHost>(services);
        script_host->apply(tree.find(), config);
        ASSERT_TRUE(loop.run_until(
                [&] {
                    daemon.pump();
                    return !daemon.sent_of("Pair").empty();
                },
                2s));
    }

    bool result(const std::string& text)
    {
        return loop.run_until(
                [&] {
                    daemon.pump();
                    return logged("RESULT " + text);
                },
                2s);
    }

    //! BlueZ asks the agent (as `sender`); the answer, a message of the type
    //! `Invalid` when there is none
    Message ask(const std::string& sender, const std::string& member,
                const std::string& about = device)
    {
        std::vector<Value> args;
        if (!about.empty()) {
            args.push_back(Value::object_path(about));
        }
        return daemon.call(sender, agent, "org.bluez.Agent1", member, args)
                .value_or(Message());
    }

    void answer_pair(bool ok, const std::string& error_name = "")
    {
        const Message call = daemon.sent_of("Pair").front();
        daemon.deliver(ok ? Message::reply_to(call, {})
                          : Message::error_to(call, error_name, "text"));
        settle();
    }

    std::unique_ptr<PluginHost> script_host;
};

} // namespace

TEST_F(BluetoothPairTest,
       a_device_without_a_pin_is_paired_trusted_and_connected)
{
    pair();
    const auto registered = daemon.sent_of("RegisterAgent");
    ASSERT_EQ(registered.size(), 1u);
    EXPECT_EQ(registered[0].path, "/org/bluez");
    EXPECT_EQ(registered[0].arg(0).as_string(), agent);
    EXPECT_EQ(registered[0].arg(1).as_string(), "NoInputNoOutput");
    EXPECT_EQ(daemon.sent_of("Pair")[0].path, device);
    // nobody asked for a default agent: the one of another program stays
    EXPECT_TRUE(daemon.sent_of("RequestDefaultAgent").empty());

    EXPECT_EQ(ask(":1.9", "RequestAuthorization").type, Message::Type::Return);

    answer_pair(true);
    ASSERT_TRUE(result("nil"));
    const auto sets = daemon.sent_of("Set");
    ASSERT_EQ(sets.size(), 1u);
    EXPECT_EQ(sets[0].path, device);
    EXPECT_EQ(sets[0].arg(0).as_string(), "org.bluez.Device1");
    EXPECT_EQ(sets[0].arg(1).as_string(), "Trusted");
    EXPECT_TRUE(sets[0].arg(2).as_bool());
    ASSERT_EQ(daemon.sent_of("Connect").size(), 1u);
    EXPECT_EQ(daemon.sent_of("Connect")[0].path, device);
    EXPECT_EQ(daemon.sent_of("UnregisterAgent").size(), 1u);
    // the agent is gone with the pairing
    EXPECT_NE(ask(":1.9", "RequestAuthorization").type, Message::Type::Return);
}

TEST_F(BluetoothPairTest, the_agent_answers_the_service_about_this_device_only)
{
    pair();
    EXPECT_EQ(ask(":1.66", "RequestAuthorization").type, Message::Type::Error);
    EXPECT_EQ(ask(":1.9", "RequestAuthorization",
                  "/org/bluez/hci0/dev_AA_BB_CC_00_00_09")
                      .type,
              Message::Type::Error);
    EXPECT_EQ(ask(":1.9", "AuthorizeService").type, Message::Type::Return);
    EXPECT_EQ(ask(":1.9", "Cancel", "").type, Message::Type::Return);
    answer_pair(true);
    EXPECT_TRUE(result("nil"));
}

TEST_F(BluetoothPairTest, a_device_that_wants_a_pin_is_told_so_and_not_trusted)
{
    pair();
    for (const char* member : {"RequestPinCode", "RequestPasskey",
                               "RequestConfirmation", "DisplayPasskey"}) {
        EXPECT_EQ(ask(":1.9", member).type, Message::Type::Error) << member;
    }
    answer_pair(false, "org.bluez.Error.AuthenticationRejected");
    EXPECT_TRUE(result(
            "This device needs a PIN or a code, which is not supported yet"));
    EXPECT_TRUE(daemon.sent_of("Set").empty());
    EXPECT_TRUE(daemon.sent_of("Connect").empty());
    EXPECT_EQ(daemon.sent_of("UnregisterAgent").size(), 1u);
}

TEST_F(BluetoothPairTest, a_pairing_that_failed_says_why)
{
    pair();
    answer_pair(false, "org.bluez.Error.AuthenticationFailed");
    EXPECT_TRUE(result("The device did not accept the pairing"));
    EXPECT_TRUE(daemon.sent_of("Set").empty());
}

TEST_F(BluetoothPairTest,
       a_device_that_is_paired_already_is_trusted_and_connected)
{
    pair();
    answer_pair(false, "org.bluez.Error.AlreadyExists");
    EXPECT_TRUE(result("nil"));
    EXPECT_EQ(daemon.sent_of("Set").size(), 1u);
}

TEST_F(BluetoothPairTest,
       a_device_that_does_not_connect_after_the_pairing_says_so)
{
    daemon.fail("Connect", "org.bluez.Error.Failed", "x");
    pair();
    answer_pair(true);
    EXPECT_TRUE(result(
            "Paired, but could not connect (is the device on and near?)"));
}

TEST_F(BluetoothPairTest,
       an_agent_that_can_not_be_registered_is_not_left_behind)
{
    daemon.fail("RegisterAgent", "org.bluez.Error.AlreadyExists", "x");
    tree.add("bt", std::string(prelude) + R"LUA(
local remote = require("bluez_dbus").new(tiny.dbus.system())
remote.read(function()
    remote.pair("AA:BB:CC:00:00:03", function(problem)
        tiny.log("RESULT " .. tostring(problem))
        tiny.log("TAKEN " .. tostring(pcall(tiny.dbus.system().export, tiny.dbus.system(),
            "/org/tinyshell/BluetoothAgent", function() end)))
    end)
end)
)LUA");
    copy_plugin(tree.path / "bt");
    script_host = std::make_unique<PluginHost>(services);
    script_host->apply(tree.find(), config);
    EXPECT_TRUE(loop.run_until(
            [&] {
                daemon.pump();
                return logged("TAKEN");
            },
            2s));
    EXPECT_TRUE(logged("RESULT Could not pair"));
    EXPECT_TRUE(logged("TAKEN true")); // the path is free again
    EXPECT_TRUE(daemon.sent_of("Pair").empty());
}

TEST_F(BluetoothPairTest, a_second_pairing_at_the_same_time_is_refused)
{
    pair();
    tree.add("bt2", std::string(prelude) + R"LUA(
local remote = require("bluez_dbus").new(tiny.dbus.system())
remote.read(function()
    remote.pair("AA:BB:CC:00:00:03", function(problem)
        tiny.log("SECOND " .. tostring(problem))
    end)
end)
)LUA");
    copy_plugin(tree.path / "bt2");
    PluginHost second(services);
    second.apply(tree.find(), config);
    EXPECT_TRUE(loop.run_until(
            [&] {
                daemon.pump();
                return logged("SECOND");
            },
            2s));
    EXPECT_TRUE(logged("SECOND Another pairing is going on"));
    second.stop();
}

TEST_F(BluetoothPairTest, an_address_that_is_not_one_is_not_paired)
{
    tree.add("bt", std::string(prelude) + R"LUA(
local remote = require("bluez_dbus").new(tiny.dbus.system())
remote.read(function()
    remote.pair("AA:BB; reboot", function(problem) tiny.log("RESULT " .. tostring(problem)) end)
end)
)LUA");
    copy_plugin(tree.path / "bt");
    script_host = std::make_unique<PluginHost>(services);
    script_host->apply(tree.find(), config);
    EXPECT_TRUE(result("Not an address of a device"));
    EXPECT_TRUE(daemon.sent_of("RegisterAgent").empty());
}

TEST_F(BluetoothPairTest, when_bluetoothd_has_no_owner_nothing_is_registered)
{
    tree.add("bt", std::string(prelude) + R"LUA(
local remote = require("bluez_dbus").new(tiny.dbus.system())
remote.read(function()
    tiny.log("READ")
    tiny.after(300, function()
        remote.pair("AA:BB:CC:00:00:03", function(problem) tiny.log("RESULT " .. tostring(problem)) end)
    end)
end)
)LUA");
    copy_plugin(tree.path / "bt");
    script_host = std::make_unique<PluginHost>(services);
    script_host->apply(tree.find(), config);
    ASSERT_TRUE(loop.run_until(
            [&] {
                daemon.pump();
                return logged("READ");
            },
            2s));
    daemon.set_owner("org.bluez", ""); // bluetoothd ends before the click
    EXPECT_TRUE(result("The Bluetooth service (bluetoothd) does not answer"));
    EXPECT_TRUE(daemon.sent_of("RegisterAgent").empty());
}

TEST_F(BluetoothBusTest,
       the_plugin_takes_the_state_from_the_bus_and_not_from_the_program)
{
    const fs::path root = tree.path / "fake";
    make_program(root / "bin");
    const fs::path calls = root / "calls.txt";
    const EnvVar path("PATH", (root / "bin").string() + ":" + getenv("PATH"));
    const EnvVar log("FAKE_CALLS", calls.string());
    add_adapter();
    add_device("AA:BB:CC:00:00:02", "Headset", true, true, 55);
    start_plugin();
    EXPECT_EQ(panel_children(), before + 1);
    EXPECT_EQ(connects, 1);
    EXPECT_EQ(reads, 1);
    EXPECT_FALSE(fs::exists(calls)); // bluetoothctl was not run
    host->stop();
    EXPECT_EQ(panel_children(), before);
}

TEST_F(BluetoothBusTest, a_burst_of_changes_is_one_look)
{
    add_adapter();
    start_plugin();
    ASSERT_EQ(reads, 1);
    for (int i = 0; i < 5; ++i) {
        daemon.signal(":1.9", "/org/bluez/hci0",
                      "org.freedesktop.DBus.Properties", "PropertiesChanged",
                      {Value::string("org.bluez.Device1"),
                       Value::dictionary({{"Connected",
                                           variant_of(Value::boolean(true))}}),
                       Value::strings({})});
    }
    settle(500ms);
    EXPECT_EQ(reads, 2);
    // what is not shown does not make a look
    daemon.signal(":1.9", "/org/bluez/hci0/dev_X",
                  "org.freedesktop.DBus.Properties", "PropertiesChanged",
                  {Value::string("org.bluez.Device1"),
                   Value::dictionary({{"RSSI", variant_of(Value::int16(-4))}}),
                   Value::strings({})});
    settle(500ms);
    EXPECT_EQ(reads, 2);
    host->stop();
}

TEST_F(BluetoothBusTest, a_change_while_a_look_runs_is_looked_at_after_it)
{
    add_adapter();
    daemon.ignore("GetManagedObjects"); // the answer comes later
    start_plugin();
    ASSERT_EQ(daemon.sent_of("GetManagedObjects").size(), 1u);
    daemon.signal(":1.9", "/org/bluez/hci0", "org.freedesktop.DBus.Properties",
                  "PropertiesChanged",
                  {Value::string("org.bluez.Adapter1"),
                   Value::dictionary(
                           {{"Powered", variant_of(Value::boolean(false))}}),
                   Value::strings({})});
    settle(400ms);
    EXPECT_EQ(daemon.sent_of("GetManagedObjects").size(), 1u); // one runs
    daemon.deliver(Message::reply_to(daemon.sent_of("GetManagedObjects")[0],
                                     {managed()}));
    settle(500ms);
    // the one that began before the change is not the last word
    EXPECT_EQ(daemon.sent_of("GetManagedObjects").size(), 2u);
    host->stop();
}

TEST_F(BluetoothBusTest,
       without_bluez_the_button_is_grey_and_nothing_goes_wrong)
{
    error = "org.freedesktop.DBus.Error.ServiceUnknown";
    start_plugin();
    EXPECT_EQ(panel_children(), before + 1);
    for (const std::string& line : lines) {
        EXPECT_EQ(line.find("attempt to"), std::string::npos) << line;
    }
    EXPECT_EQ(reads, 1);
    host->stop();
}

TEST_F(BluetoothBusTest, a_bus_that_is_lost_is_given_up_for_the_program)
{
    const fs::path root = tree.path / "fake";
    make_program(root / "bin");
    const fs::path calls = root / "calls.txt";
    const EnvVar path("PATH", (root / "bin").string() + ":" + getenv("PATH"));
    const EnvVar log("FAKE_CALLS", calls.string());
    error = "org.freedesktop.DBus.Error.Disconnected";
    start_plugin();
    EXPECT_EQ(panel_children(), before + 1);
    EXPECT_EQ(host->error_of("bt"), "");
    host->stop();
}

//! Opens the window of the button with a click
static void click_button(const std::vector<Window>& children)
{
    XEvent release = make_event(ButtonRelease);
    release.xbutton.button = Button1;
    send(children.back(), make_event(EnterNotify));
    send(children.back(), release);
}

TEST_F(BluetoothBusTest, the_window_makes_the_controller_look_for_new_devices)
{
    add_adapter();
    add_device("AA:BB:CC:00:00:03", "Speaker", false, false, std::nullopt, -60);
    daemon.answer("StartDiscovery", {});
    daemon.answer("StopDiscovery", {});
    start_plugin();
    EXPECT_TRUE(daemon.sent_of("StartDiscovery").empty()); // not before a click
    const auto roots = children_of(root_window());
    click_button(children_of(panel.get_window()));
    ASSERT_TRUE(loop.run_until(
            [&] {
                daemon.pump();
                return !daemon.sent_of("StartDiscovery").empty();
            },
            2s));
    EXPECT_EQ(daemon.sent_of("StartDiscovery")[0].path, "/org/bluez/hci0");
    settle(300ms);
    EXPECT_EQ(daemon.sent_of("StartDiscovery").size(), 1u); // once
    // the window is closed with Escape, and the look stops by itself
    for (const ::Window w : children_of(root_window())) {
        if (std::find(roots.begin(), roots.end(), w) == roots.end()) {
            type_key(w, XK_Escape);
        }
    }
    EXPECT_TRUE(loop.run_until(
            [&] {
                daemon.pump();
                return !daemon.sent_of("StopDiscovery").empty();
            },
            8s));
    host->stop();
}

TEST_F(BluetoothBusTest, a_device_around_is_paired_and_the_search_stops)
{
    add_adapter();
    add_device("AA:BB:CC:00:00:03", "Speaker", false, false, std::nullopt, -60);
    daemon.answer("StartDiscovery", {});
    daemon.answer("StopDiscovery", {});
    daemon.answer("RegisterAgent", {});
    daemon.answer("UnregisterAgent", {});
    daemon.answer("Set", {});
    daemon.answer("Connect", {});
    daemon.ignore("Pair"); // BlueZ answers when the pairing is over
    // what the window does: it is opened, and later a row of it is clicked
    start_plugin(R"LUA(
tiny.after(100, function() search_window = true; look() end)
tiny.after(900, function()
    ui.on.pair({address = "AA:BB:CC:00:00:03", name = "Speaker"})
end)
)LUA");
    ASSERT_TRUE(loop.run_until(
            [&] {
                daemon.pump();
                return !daemon.sent_of("Pair").empty();
            },
            3s));
    EXPECT_EQ(daemon.sent_of("StartDiscovery").size(), 1u);
    EXPECT_EQ(daemon.sent_of("StopDiscovery").size(), 1u); // not while it pairs
    EXPECT_EQ(daemon.sent_of("RegisterAgent").size(), 1u);
    EXPECT_EQ(daemon.sent_of("Pair")[0].path,
              "/org/bluez/hci0/dev_AA_BB_CC_00_00_03");
    // the controller says that it stopped: that is no reason to look again
    settle(400ms);
    EXPECT_EQ(daemon.sent_of("StartDiscovery").size(), 1u);
    daemon.deliver(Message::reply_to(daemon.sent_of("Pair").front(), {}));
    settle(400ms);
    EXPECT_EQ(daemon.sent_of("Connect").size(), 1u);
    EXPECT_EQ(daemon.sent_of("StartDiscovery").size(), 1u);
    host->stop();
}

TEST_F(BluetoothBusTest, a_computer_without_a_bus_is_not_asked_at_every_look)
{
    const fs::path empty = tree.path / "nobin";
    fs::create_directories(empty);
    const EnvVar path("PATH", empty.string()); // no bluetoothctl either
    services.connect_bus = [this](BusType,
                                  std::string& reason) -> std::unique_ptr<Bus> {
        ++connects;
        reason = "no bus here";
        return nullptr;
    };
    start_plugin("for i = 1, 5 do tiny.after(50 * i, look) end");
    settle(400ms);
    EXPECT_EQ(connects, 1);
    EXPECT_EQ(panel_children(), before + 1); // the grey button
    EXPECT_TRUE(logged("bluetoothctl (BlueZ) is not installed"));
    host->stop();
}

TEST_F(BluetoothBusTest, a_controller_that_is_off_does_not_look_for_devices)
{
    add_adapter(false);
    daemon.answer("StartDiscovery", {});
    start_plugin();
    click_button(children_of(panel.get_window()));
    settle(400ms);
    EXPECT_TRUE(daemon.sent_of("StartDiscovery").empty());
    host->stop();
}

#endif // TINY_HAVE_LUA
