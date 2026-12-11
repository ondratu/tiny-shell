#include "host_fixture.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#ifdef TINY_HAVE_LUA

// The brightness plugin is Lua. Some tests copy its files into a plugin of
// their own and replace plugin.lua by a script that looks at the model, the
// view and the parsers; the script says when it is done. The others run the
// whole plugin with the programs of the system (busctl, dbus-send,
// brightnessctl, xbacklight, backlight, wsconsctl, sysctl) replaced by scripts
// that print the files of tests/plugin/brightness/ and write down how they were
// called, and /sys by a directory of the test. The PATH has only these scripts,
// so the backlight of the computer that runs the tests is never changed.

namespace {

namespace fs = std::filesystem;

const char* const prelude = R"LUA(
local function eq(got, want, what)
    if got ~= want then
        tiny.log("FAIL " .. what .. ": got " .. tostring(got) .. ", want " .. tostring(want))
    end
end
local function near(got, want, what)
    if type(got) ~= "number" or math.abs(got - want) > 0.0001 then
        tiny.log("FAIL " .. what .. ": got " .. tostring(got) .. ", want " .. tostring(want))
    end
end
local function fixture(name)
    return assert(tiny.read_file(tiny.plugin.dir .. "/fixtures/" .. name))
end
local function done()
    tiny.log("DONE")
end
)LUA";

class BrightnessTest : public HostTest {
  protected:
    void SetUp() override
    {
        source = "data/tiny-shell/plugins/brightness";
        if (!fs::exists(source)) {
            GTEST_SKIP() << "run from the directory of the sources";
        }
        root = tree.path / "fake";
        bin = root / "bin";
        sys = root / "sys";
        calls = root / "calls.txt";
        fs::create_directories(bin);
        fs::create_directories(sys / "intel_backlight");
        std::ofstream(sys / "intel_backlight" / "brightness") << "19200\n";
        std::ofstream(sys / "intel_backlight" / "max_brightness") << "48000\n";
        std::ofstream(sys / "intel_backlight" / "type") << "raw\n";
        services.show_osd = [this](const tiny::wm::OsdContent& content,
                                   std::chrono::milliseconds) {
            shown.push_back(content);
        };
        services.hide_osd = [] {};
        keys.attach(services);
    }

    //! Copies the files of the plugin, `main` as plugin.lua
    void copy_plugin(const std::string& main, const std::string& ini)
    {
        const fs::path dir = tree.path / "light";
        tree.add("light", main, ini);
        for (const auto& entry : fs::directory_iterator(source)) {
            if (entry.path().extension() == ".lua" &&
                entry.path().filename() != "plugin.lua") {
                fs::copy_file(entry.path(), dir / entry.path().filename(),
                              fs::copy_options::overwrite_existing);
            }
        }
        fs::create_directories(dir / "fixtures");
        for (const auto& entry :
             fs::directory_iterator("tests/plugin/brightness")) {
            fs::copy_file(entry.path(),
                          dir / "fixtures" / entry.path().filename(),
                          fs::copy_options::overwrite_existing);
        }
    }

    //! Runs the script in the plugin; true when it said DONE and nothing FAIL
    bool run(const std::string& body)
    {
        copy_plugin(std::string(prelude) + body, "[plugin]\nenabled = yes\n");
        PluginHost host(services);
        host.apply(tree.find(), config);
        const bool finished =
                loop.run_until([&] { return logged("plugin light: DONE"); });
        for (const std::string& line : lines) {
            if (line.find("FAIL") != std::string::npos) {
                ADD_FAILURE() << line;
            }
        }
        EXPECT_EQ(host.error_of("light"), "");
        EXPECT_TRUE(finished) << "the script did not finish";
        host.stop();
        return finished;
    }

    //! A program that notes how it was called and then does `body`
    void program(const std::string& name, const std::string& body)
    {
        const fs::path path = bin / name;
        std::ofstream(path) << "#!/bin/sh\necho \"" << name << " $*\" >> \""
                            << calls.string() << "\"\nF=\""
                            << fs::absolute("tests/plugin/brightness").string()
                            << "\"\nS=\"" << sys.string() << "\"\n"
                            << body;
        fs::permissions(path, fs::perms::owner_all);
    }

    //! A program that writes its last argument (`prefix` and a value) to /sys
    void setter(const std::string& name, const std::string& prefix = "",
                const std::string& before = "")
    {
        program(name, before + "for v; do :; done\necho \"${v#" + prefix +
                              "}\" > \"$S/intel_backlight/brightness\"\n");
    }

    //! busctl of systemd that asks logind
    void busctl(const std::string& before = "")
    {
        setter("busctl", "", before);
    }

    //! What busctl is called with to set `value`
    static std::string logind(const std::string& value)
    {
        return "busctl call org.freedesktop.login1 "
               "/org/freedesktop/login1/session/auto "
               "org.freedesktop.login1.Session SetBrightness ssu backlight "
               "intel_backlight " +
               value + "\n";
    }

    //! Waits until the icon is in the panel
    bool ready()
    {
        return loop.run_until([&] { return icons() == 1; });
    }

    std::string written() const
    {
        std::ifstream in(calls);
        return {std::istreambuf_iterator<char>(in),
                std::istreambuf_iterator<char>()};
    }

    bool wait_for(const std::string& call)
    {
        return loop.run_until(
                [&] { return written().find(call) != std::string::npos; });
    }

    //! Starts the whole plugin as if on `platform`
    void start(const std::string& platform = "linux")
    {
        const std::string before = "tiny.platform = '" + platform +
                                   "'\n"
                                   "require('sysfs').SYS = '" +
                                   sys.string() + "/'\n";
        std::stringstream main;
        main << before << std::ifstream(source / "plugin.lua").rdbuf();
        copy_plugin(
                main.str(),
                "[plugin]\nenabled = yes\napi = 1\n"
                "settings = icon;percent;step;keys\n"
                "[setting.icon]\ntype = bool\ndefault = " +
                        std::string(icon ? "yes" : "no") +
                        "\n"
                        "[setting.percent]\ntype = bool\ndefault = yes\n"
                        "[setting.step]\ntype = number\ndefault = 5\n"
                        "[setting.keys]\ntype = choice\n"
                        "choices = auto=A;change=C;show=S;no=N\ndefault = " +
                        key_mode + "\n");
        base = panel_children();
        running = std::make_unique<PluginHost>(services);
        running->apply(tree.find(), config);
        panel.map_all();
        EXPECT_EQ(running->error_of("light"), "");
    }

    //! The widgets that the plugin made
    size_t icons() { return panel_children() - base; }

    //! The button of the plugin, None before it is made
    ::Window button() { return children_of(panel.get_window()).back(); }

    //! Lets the loop run for a while
    void wait(std::chrono::milliseconds time)
    {
        loop.run_until([] { return false; }, time);
    }

    bool shows(const std::string& text)
    {
        return loop.run_until(
                [&] { return !shown.empty() && shown.back().text == text; });
    }

    void TearDown() override
    {
        if (running) {
            EXPECT_EQ(running->error_of("light"), "");
            running->stop();
        }
        for (const std::string& line : lines) {
            EXPECT_EQ(line.find("stack traceback"), std::string::npos) << line;
            EXPECT_EQ(line.find("attempt to"), std::string::npos) << line;
        }
    }

    fs::path source;
    fs::path root;
    fs::path bin;
    fs::path sys;
    fs::path calls;
    std::vector<tiny::wm::OsdContent> shown;
    std::unique_ptr<PluginHost> running;
    FakeKeys keys;
    std::string key_mode = "auto"; //!< the setting `keys`
    bool icon = true;              //!< the setting `icon`
    size_t base = 0; //!< the children of the panel before the plugin
};

//! The path with the fake programs only
std::string only(const fs::path& bin)
{
    return bin.string();
}

} // namespace

TEST_F(BrightnessTest, the_steps_follow_the_levels_of_the_system)
{
    EXPECT_TRUE(run(R"LUA(
local model = require("model")
near(model.step(0.4, 0.05), 0.45, "up in percent")
near(model.step(0.4, -0.05), 0.35, "down in percent")
eq(model.step(0.98, 0.05), 1, "not over the full")
eq(model.step(1, 0.05), 1, "full stays full")
near(model.step(0.04, -0.05), 0.01, "not dark")
near(model.step(0.01, -0.05), 0.01, "the lowest stays")
eq(model.step(0, -0.05), 0, "dark that the system set is kept")
-- a backlight of 7 levels: a step is a level at least
near(model.step(3 / 7, 0.05, 1 / 7), 4 / 7, "a level up")
near(model.step(3 / 7, -0.05, 1 / 7), 2 / 7, "a level down")
near(model.step(1 / 7, -0.05, 1 / 7), 1 / 7, "the lowest level")
-- a fine one: the step is snapped to its levels
near(model.step(0.4, 0.05, 1 / 48000), 0.45, "fine levels")
near(model.parse_percent("display.brightness=50.00%"), 0.5, "wsconsctl")
near(model.parse_percent("39.999\n"), 0.39999, "xbacklight")
eq(model.parse_percent(""), nil, "nothing")
eq(model.parse_percent("150"), 1, "not over the full")
eq(model.percent(0.454), 45, "percent")
done()
)LUA"));
}

TEST_F(BrightnessTest, the_programs_of_the_systems_are_read)
{
    EXPECT_TRUE(run(R"LUA(
local order = require("sysfs").order
eq(table.concat(order({{name = "intel_backlight", type = "raw"}, {name = "acpi_video0", type = "firmware"},
    {name = "dell_backlight", type = "platform"}}), " "), "acpi_video0 dell_backlight intel_backlight",
    "the firmware, the platform, the graphic card")
eq(table.concat(order({{name = "a"}, {name = "b", type = "raw"}, {name = "c", type = "raw"}}), " "),
    "b c a", "an unknown type last, the same ones as they came")
eq(#order({}), 0, "none")
local light = require("xbacklight").parse(fixture("xbacklight.txt"))
near(light.level, 0.4, "xbacklight level")
eq(require("xbacklight").parse(""), nil, "xbacklight nothing")
light = require("wsconsctl").parse(fixture("wsconsctl.txt"))
near(light.level, 0.4, "wsconsctl level")
eq(require("wsconsctl").parse("keyboard.type=pc-xt\n"), nil, "wsconsctl nothing")
light = require("acpiout").parse(fixture("sysctl-acpi.txt"))
eq(light.name, "acpiout1", "the output with a brightness")
near(light.level, 0.4, "acpiout level")
eq(require("acpiout").parse("hw.acpi.root = 1\n"), nil, "acpiout nothing")
done()
)LUA"));
}

TEST_F(BrightnessTest, the_display_and_the_window)
{
    EXPECT_TRUE(run(R"LUA(
local view = require("view")
local osd = view.osd({level = 0.45})
eq(osd.icon, "display-brightness", "icon")
eq(osd.level, 0.45, "level")
eq(osd.text, "45%", "text")
osd = view.osd(nil, "brightnessctl found no backlight")
eq(osd.icon, nil, "no icon without a backlight")
eq(osd.icon_under, "display-brightness", "dimmed")
eq(osd.text, "brightnessctl found no backlight", "why")
eq(view.panel({level = 0.5}, {percent = true}).text, "50%", "percent")
eq(view.panel({level = 0.5}, {}).text, "", "no percent")
eq(view.panel(nil, {}).under, "display-brightness", "dimmed in the panel")
local asked
local ui = {on = {level = function(level) asked = level end}}
local window = view.popup({level = 0.3, name = "intel_backlight"}, nil, ui)
eq(window.value, "30%", "value")
local fader = window.sections[1].faders[1]
eq(fader.level, 0.3, "the slider")
eq(fader.tooltip, "intel_backlight", "the name")
eq(fader.on_mute, nil, "no mute")
fader.on_level(0.7)
eq(asked, 0.7, "the slider changes it")
ui.message = "xbacklight failed"
eq(view.popup({level = 0.3}, nil, ui).subtitle, "xbacklight failed", "a change that failed")
window = view.popup(nil, "xbacklight found no backlight", ui)
eq(window.subtitle, "xbacklight found no backlight", "why")
eq(window.sections, nil, "no slider")
done()
)LUA"));
}

TEST_F(BrightnessTest, the_keys_change_the_brightness_and_show_it)
{
    busctl();
    const EnvVar path("PATH", only(bin));
    start();
    ASSERT_TRUE(ready()) << "the icon";
    ASSERT_EQ(keys.grabbed.size(), 2u);

    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    ASSERT_TRUE(wait_for(logind("21600")));
    ASSERT_FALSE(shown.empty());
    EXPECT_EQ(shown.back().text, "45%");
    EXPECT_EQ(shown.back().icon, "display-brightness");
    EXPECT_NEAR(shown.back().level.value_or(0), 0.45, 0.001);
    wait(200ms);
    // the next step goes on from what /sys says now
    ASSERT_TRUE(keys.press("XF86MonBrightnessDown"));
    ASSERT_TRUE(wait_for(logind("19200")));
    EXPECT_TRUE(shows("40%"));
    // it is read from /sys: no program was run for it
    EXPECT_EQ(written(), logind("21600") + logind("19200"));

    running->stop();
    EXPECT_TRUE(keys.grabbed.empty()) << "the keys go with the plugin";
}

TEST_F(BrightnessTest, the_wheel_over_the_icon_changes_the_brightness)
{
    busctl();
    const EnvVar path("PATH", only(bin));
    start();
    ASSERT_TRUE(ready());
    XEvent e = make_event(ButtonPress);
    e.xbutton.window = button();
    e.xbutton.button = Button4;
    send(button(), e);
    ASSERT_TRUE(wait_for(logind("21600")));
    EXPECT_TRUE(shows("45%"));
}

TEST_F(BrightnessTest, quick_presses_are_added_up)
{
    busctl("/bin/sleep 0.3\n");
    const EnvVar path("PATH", only(bin));
    start();
    ASSERT_TRUE(ready());
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    ASSERT_TRUE(wait_for(logind("21600")));
    for (int i = 0; i < 3; ++i) {
        ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    }
    // 40 % + 4 * 5 %; only the newest of the waiting changes was made
    ASSERT_TRUE(wait_for(logind("28800")));
    EXPECT_EQ(shown.back().text, "60%");
    EXPECT_EQ(written().find("24000"), std::string::npos) << written();
}

TEST_F(BrightnessTest, the_keys_only_show_what_the_system_changed)
{
    key_mode = "show";
    busctl();
    const EnvVar path("PATH", only(bin));
    start();
    ASSERT_TRUE(ready());
    std::ofstream(sys / "intel_backlight" / "brightness") << "24000\n";
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    EXPECT_TRUE(shows("50%"));
    EXPECT_EQ(written(), "");
}

TEST_F(BrightnessTest, the_keys_can_be_left_to_other_programs)
{
    key_mode = "no";
    busctl();
    const EnvVar path("PATH", only(bin));
    start();
    ASSERT_TRUE(ready());
    EXPECT_TRUE(keys.grabbed.empty());
}

TEST_F(BrightnessTest, without_the_icon_the_keys_still_work)
{
    icon = false;
    busctl();
    const EnvVar path("PATH", only(bin));
    start();
    wait(200ms);
    EXPECT_EQ(written(), "") << "nothing is run before a key";
    EXPECT_EQ(icons(), 0u);
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    ASSERT_TRUE(wait_for(logind("21600")));
    EXPECT_TRUE(shows("45%"));
    EXPECT_EQ(icons(), 0u);
}

TEST_F(BrightnessTest, without_a_backlight_there_is_no_icon)
{
    fs::remove_all(sys / "intel_backlight");
    busctl();
    program("xbacklight", "exit 1\n");
    const EnvVar path("PATH", only(bin));
    start();
    ASSERT_TRUE(wait_for("xbacklight -get"));
    wait(100ms);
    EXPECT_EQ(icons(), 0u);
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    EXPECT_TRUE(shows("xbacklight found no backlight"));
    EXPECT_EQ(shown.back().icon, "");
    EXPECT_EQ(shown.back().icon_under, "display-brightness");
}

TEST_F(BrightnessTest, xbacklight_is_used_without_a_backlight_of_the_kernel)
{
    fs::remove_all(sys / "intel_backlight");
    program("xbacklight", "case \"$*\" in\n"
                          "  -get) /bin/cat \"$F/xbacklight.txt\" ;;\n"
                          "esac\n");
    const EnvVar path("PATH", only(bin));
    start();
    ASSERT_TRUE(wait_for("xbacklight -get"));
    wait(100ms);
    ASSERT_TRUE(keys.press("XF86MonBrightnessDown"));
    ASSERT_TRUE(wait_for("xbacklight -set 35\n"));
    EXPECT_TRUE(shows("35%"));
}

TEST_F(BrightnessTest, after_a_failed_change_the_system_is_read_again)
{
    fs::remove_all(sys / "intel_backlight");
    program("xbacklight", "case \"$*\" in\n"
                          "  -get) /bin/cat \"$F/xbacklight.txt\" ;;\n"
                          "  *) exit 1 ;;\n"
                          "esac\n");
    const EnvVar path("PATH", only(bin));
    start();
    ASSERT_TRUE(wait_for("xbacklight -get"));
    wait(100ms);
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    ASSERT_TRUE(wait_for("xbacklight -set 45\n"));
    ASSERT_TRUE(loop.run_until([&] {
        const std::string log = written();
        return log.find("-get", log.find("-set 45")) != std::string::npos;
    })) << "read again";
    wait(100ms);
    // the next step goes from what the system has, not from what failed
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    ASSERT_TRUE(loop.run_until([&] {
        const std::string log = written();
        return log.find("-set 45") != log.rfind("-set 45");
    })) << written();
    EXPECT_EQ(written().find("-set 50"), std::string::npos);
}

TEST_F(BrightnessTest, without_busctl_logind_is_asked_by_dbus_send)
{
    setter("dbus-send", "uint32:");
    const EnvVar path("PATH", only(bin));
    start();
    ASSERT_TRUE(ready());
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    ASSERT_TRUE(wait_for(
            "dbus-send --system --print-reply --dest=org.freedesktop.login1 "
            "/org/freedesktop/login1/session/auto "
            "org.freedesktop.login1.Session.SetBrightness string:backlight "
            "string:intel_backlight uint32:21600\n"));
    EXPECT_TRUE(shows("45%"));
}

TEST_F(BrightnessTest, when_logind_refuses_brightnessctl_changes_it)
{
    program("busctl", "echo 'Access denied' >&2; exit 1\n");
    setter("dbus-send", "uint32:");
    setter("brightnessctl");
    const EnvVar path("PATH", only(bin));
    start();
    ASSERT_TRUE(ready());
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    ASSERT_TRUE(wait_for("brightnessctl -q -d intel_backlight set 21600\n"));
    EXPECT_TRUE(shows("45%"));
    wait(200ms);
    // the one that worked is asked first the next time
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    ASSERT_TRUE(wait_for("set 24000\n"));
    const std::string log = written();
    EXPECT_EQ(log.find("busctl"), log.rfind("busctl")) << log;
    EXPECT_EQ(log.find("dbus-send"), std::string::npos)
            << "logind is asked once";
}

TEST_F(BrightnessTest, a_refusal_of_logind_tells_what_to_install)
{
    program("busctl", "exit 1\n");
    const EnvVar path("PATH", only(bin));
    start();
    ASSERT_TRUE(ready());
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    EXPECT_TRUE(shows("busctl failed; install brightnessctl to change the "
                      "brightness"));
}

TEST_F(BrightnessTest, xbacklight_changes_it_when_nothing_else_can)
{
    program("xbacklight", "exit 0\n");
    const EnvVar path("PATH", only(bin));
    start();
    ASSERT_TRUE(ready());
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    ASSERT_TRUE(wait_for("xbacklight -set 45\n"));
    EXPECT_TRUE(shows("45%"));
    EXPECT_EQ(written().find("-get"), std::string::npos)
            << "read in /sys: " << written();
}

TEST_F(BrightnessTest,
       a_backlight_that_can_not_be_read_gives_the_turn_to_the_next)
{
    // the one of the firmware comes first, but it has no levels here
    fs::create_directories(sys / "acpi_video0");
    std::ofstream(sys / "acpi_video0" / "type") << "firmware\n";
    std::ofstream(sys / "acpi_video0" / "brightness") << "0\n";
    std::ofstream(sys / "acpi_video0" / "max_brightness") << "0\n";
    busctl();
    const EnvVar path("PATH", only(bin));
    start();
    ASSERT_TRUE(ready());
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    EXPECT_TRUE(wait_for(logind("21600")));
}

TEST_F(BrightnessTest,
       a_backlight_that_nothing_can_change_has_an_icon_that_says_why)
{
    const EnvVar path("PATH", only(bin));
    start();
    ASSERT_TRUE(ready())
            << "the backlight of the kernel is read without a program";
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    EXPECT_TRUE(shows("Install brightnessctl to change the brightness"));
    EXPECT_EQ(shown.back().icon_under, "display-brightness");
}

TEST_F(BrightnessTest, the_backlight_of_freebsd)
{
    program("backlight", "case \"$*\" in\n"
                         "  -q) /bin/cat \"$F/backlight.txt\" ;;\n"
                         "esac\n");
    const EnvVar path("PATH", only(bin));
    start("freebsd");
    ASSERT_TRUE(wait_for("backlight -q"));
    wait(100ms);
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    ASSERT_TRUE(wait_for("backlight 45\n"));
    EXPECT_TRUE(shows("45%"));
}

TEST_F(BrightnessTest, the_display_of_openbsd)
{
    key_mode = "change";
    program("xbacklight", "exit 1\n");
    program("wsconsctl", "case \"$*\" in\n"
                         "  display.brightness) /bin/cat "
                         "\"$F/wsconsctl.txt\" ;;\n"
                         "esac\n");
    const EnvVar path("PATH", only(bin));
    start("openbsd");
    ASSERT_TRUE(wait_for("wsconsctl display.brightness\n"));
    wait(100ms);
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    ASSERT_TRUE(wait_for("wsconsctl display.brightness=45\n"));
    EXPECT_TRUE(shows("45%"));
    // the kernel took the nearest of its levels, 40 % again: the next step
    // goes on from where this one aimed, so the light does not get stuck
    ASSERT_TRUE(loop.run_until([&] {
        const std::string log = written();
        return log.find("display.brightness\n",
                        log.find("display.brightness=45")) != std::string::npos;
    }));
    wait(100ms);
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    EXPECT_TRUE(wait_for("wsconsctl display.brightness=50\n"));
}

TEST_F(BrightnessTest, the_acpi_output_of_netbsd)
{
    key_mode = "change";
    program("xbacklight", "exit 1\n");
    program("sysctl", "case \"$*\" in\n"
                      "  hw.acpi) /bin/cat \"$F/sysctl-acpi.txt\" ;;\n"
                      "esac\n");
    const EnvVar path("PATH", only(bin));
    start("netbsd");
    ASSERT_TRUE(wait_for("sysctl hw.acpi\n"));
    wait(100ms);
    ASSERT_TRUE(keys.press("XF86MonBrightnessDown"));
    ASSERT_TRUE(wait_for("sysctl -w hw.acpi.acpiout1.brightness=35\n"));
    EXPECT_TRUE(shows("35%"));
}

TEST_F(BrightnessTest, on_openbsd_the_keys_only_show_it_by_default)
{
    program("xbacklight", "exit 1\n");
    program("wsconsctl", "case \"$*\" in\n"
                         "  display.brightness) /bin/cat "
                         "\"$F/wsconsctl.txt\" ;;\n"
                         "esac\n");
    const EnvVar path("PATH", only(bin));
    start("openbsd");
    ASSERT_TRUE(wait_for("wsconsctl display.brightness\n"));
    wait(100ms);
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    EXPECT_TRUE(shows("40%"));
    EXPECT_EQ(written().find("display.brightness="), std::string::npos)
            << written();
}

TEST_F(BrightnessTest, on_openbsd_a_light_that_can_not_be_read_shows_nothing)
{
    program("xbacklight", "exit 1\n");
    program("wsconsctl", "exit 1\n"); // no right to /dev/ttyC0
    const EnvVar path("PATH", only(bin));
    start("openbsd");
    ASSERT_TRUE(wait_for("wsconsctl display.brightness\n"));
    for (int i = 0; i < 2; ++i) {
        ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
        wait(400ms);
    }
    EXPECT_TRUE(shown.empty()) << "the kernel changed it all the same";
    EXPECT_EQ(std::count_if(lines.begin(), lines.end(),
                            [](const std::string& line) {
                                return line.find("the brightness can't be "
                                                 "shown: xbacklight found no "
                                                 "backlight") !=
                                       std::string::npos;
                            }),
              1)
            << ::testing::PrintToString(lines);
}

TEST_F(BrightnessTest, the_reason_of_freebsd_is_told)
{
    program("backlight", "exit 1\n");
    program("xbacklight", "exit 1\n");
    const EnvVar path("PATH", only(bin));
    start("freebsd");
    ASSERT_TRUE(wait_for("xbacklight -get"));
    wait(100ms);
    ASSERT_TRUE(keys.press("XF86MonBrightnessUp"));
    EXPECT_TRUE(shows("backlight failed"));
}

TEST_F(BrightnessTest, a_key_that_another_program_has_is_told)
{
    keys.refuse = true;
    busctl();
    const EnvVar path("PATH", only(bin));
    start();
    ASSERT_TRUE(ready());
    EXPECT_TRUE(logged("the key XF86MonBrightnessUp is not taken: another "
                       "program has the key"));
}

#endif // TINY_HAVE_LUA
