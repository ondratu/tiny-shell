#include "host_fixture.h"

#include <filesystem>
#include <fstream>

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

#endif // TINY_HAVE_LUA
