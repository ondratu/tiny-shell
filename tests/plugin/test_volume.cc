#include "host_fixture.h"

#include <filesystem>
#include <fstream>
#include <sstream>

#ifdef TINY_HAVE_LUA

// The volume plugin is Lua. Most of the tests copy its files into a plugin of
// their own and replace plugin.lua by a script that looks at the model, the
// window and the parsers of the backends; the script says when it is done. The
// others run the whole plugin with the programs of the system (pactl, wpctl,
// pw-dump, pw-cli, amixer) replaced by scripts that print the files of
// tests/plugin/volume/ and write down how they were called.

namespace {

namespace fs = std::filesystem;

const char* const prelude = R"LUA(
local function eq(got, want, what)
    if got ~= want then
        tiny.log("FAIL " .. what .. ": got " .. tostring(got) .. ", want " .. tostring(want))
    end
end
local function near(got, want, what)
    if type(got) ~= "number" or math.abs(got - want) > 0.001 then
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
local function json(name)
    return assert(tiny.json.decode(fixture(name)))
end
local function done()
    tiny.log("DONE")
end
)LUA";

class VolumeTest : public HostTest {
  protected:
    void SetUp() override
    {
        source = "data/tiny-shell/plugins/volume";
        if (!fs::exists(source)) {
            GTEST_SKIP() << "run from the directory of the sources";
        }
        root = tree.path / "fake";
        bin = root / "bin";
        calls = root / "calls.txt";
        fs::create_directories(bin);
        services.show_osd = [this](const tiny::wm::OsdContent& content,
                                   std::chrono::milliseconds) {
            shown.push_back(content);
        };
        services.hide_osd = [] {};
        keys.attach(services);
    }

    //! Runs the script in the plugin; true when it said DONE and nothing FAIL
    bool run(const std::string& body)
    {
        const fs::path dir = tree.path / "vol";
        tree.add("vol", std::string(prelude) + body);
        for (const auto& entry : fs::directory_iterator(source)) {
            if (entry.path().extension() == ".lua" &&
                entry.path().filename() != "plugin.lua") {
                fs::copy_file(entry.path(), dir / entry.path().filename(),
                              fs::copy_options::overwrite_existing);
            }
        }
        fs::create_directories(dir / "fixtures");
        for (const auto& entry :
             fs::directory_iterator("tests/plugin/volume")) {
            fs::copy_file(entry.path(),
                          dir / "fixtures" / entry.path().filename(),
                          fs::copy_options::overwrite_existing);
        }
        PluginHost host(services);
        host.apply(tree.find(), config);
        const bool finished =
                loop.run_until([&] { return logged("plugin vol: DONE"); });
        for (const std::string& line : lines) {
            if (line.find("FAIL") != std::string::npos) {
                ADD_FAILURE() << line;
            }
        }
        EXPECT_EQ(host.error_of("vol"), "");
        EXPECT_TRUE(finished) << "the script did not finish";
        host.stop();
        return finished;
    }

    //! A program that notes how it was called and then does `body`
    void program(const std::string& name, const std::string& body)
    {
        const fs::path path = bin / name;
        std::ofstream(path)
                << "#!/bin/sh\necho \"" << name << " $*\" >> \""
                << calls.string() << "\"\nF=\""
                << fs::absolute("tests/plugin/volume").string() << "\"\n"
                << body;
        fs::permissions(path, fs::perms::owner_all);
    }

    void pactl(const std::string& on_change = "")
    {
        program("pactl",
                "case \"$*\" in\n"
                "  *info) /bin/cat \"$F/pactl-info.json\" ;;\n"
                "  *'list sinks') /bin/cat \"$F/pactl-sinks.json\" ;;\n"
                "  *'list sources') /bin/cat \"$F/pactl-sources.json\" ;;\n"
                "  *'list sink-inputs') /bin/cat "
                "\"$F/pactl-inputs.json\" ;;\n"
                "  *) :\n" +
                        on_change + " ;;\nesac\n");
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

    //! Starts the whole plugin, with `before` run ahead of it; its button
    ::Window start(const std::string& before = "")
    {
        tree.add("vol", "",
                 "[plugin]\nenabled = yes\napi = 1\n"
                 "settings = percent;step;keys;interval\n"
                 "[setting.percent]\ntype = bool\ndefault = yes\n"
                 "[setting.step]\ntype = number\ndefault = 5\n"
                 "[setting.keys]\ntype = choice\n"
                 "choices = auto=A;change=C;show=S;no=N\ndefault = " +
                         key_mode +
                         "\n"
                         "[setting.interval]\ntype = number\n"
                         "default = 60\n");
        for (const auto& entry : fs::directory_iterator(source)) {
            if (entry.path().extension() == ".lua") {
                fs::copy_file(entry.path(),
                              tree.path / "vol" / entry.path().filename(),
                              fs::copy_options::overwrite_existing);
            }
        }
        if (!before.empty()) {
            const fs::path main = tree.path / "vol" / "plugin.lua";
            std::stringstream whole;
            whole << before << std::ifstream(main).rdbuf();
            std::ofstream(main) << whole.str();
        }
        running = std::make_unique<PluginHost>(services);
        running->apply(tree.find(), config);
        panel.map_all();
        EXPECT_EQ(running->error_of("vol"), "");
        return children_of(panel.get_window()).back();
    }

    static void wheel(::Window button, unsigned direction)
    {
        XEvent e = make_event(ButtonPress);
        e.xbutton.window = button;
        e.xbutton.button = direction;
        send(button, e);
    }

    //! Clicks the button; the window that opens
    static ::Window open(::Window button)
    {
        const auto before = mapped_children_of(root_window());
        send(button, make_event(EnterNotify));
        send(button, make_event(ButtonRelease));
        for (const ::Window w : mapped_children_of(root_window())) {
            if (attributes_of(w).c_class == InputOutput &&
                std::find(before.begin(), before.end(), w) == before.end()) {
                return w;
            }
        }
        return None;
    }

    //! Lets the loop run for a while
    void wait(std::chrono::milliseconds time)
    {
        loop.run_until([] { return false; }, time);
    }

    void TearDown() override
    {
        if (running) {
            EXPECT_EQ(running->error_of("vol"), "");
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
    fs::path calls;
    std::vector<tiny::wm::OsdContent> shown;
    std::unique_ptr<PluginHost> running;
    FakeKeys keys;
    std::string key_mode = "auto"; //!< the setting `keys`
};

//! The path with the fake programs first
std::string with_first(const fs::path& bin)
{
    return bin.string() + ":" + getenv("PATH");
}

} // namespace

TEST_F(VolumeTest,
       the_model_keeps_the_balance_and_does_not_pass_the_full_volume)
{
    EXPECT_TRUE(run(R"LUA(
local model = require("model")
eq(model.level({volumes = {0.2, 0.7}}), 0.7, "the louder channel")
eq(model.balance({0.5, 0.5}), 0, "the middle")
near(model.balance({0.5, 0.25}), -0.5, "to the left")
near(model.balance({0.25, 0.5}), 0.5, "to the right")
eq(model.balance({0, 0}), nil, "silence")
eq(model.balance({1}), nil, "one channel")
local two = model.balanced(0.8, 0.25)
near(two[1], 0.6, "left of right balance")
near(two[2], 0.8, "right of right balance")
two = model.balanced(0.8, -1)
near(two[2], 0, "only the left")
two = model.scaled({0.5, 0.25}, 1)
near(two[2], 0.5, "the ratio stays")
two = model.scaled({0, 0}, 0.4, -0.5)
near(two[2], 0.2, "the balance of before silence")
local six = model.scaled({0, 0, 0, 0, 0, 0}, 0.4)
near(six[6], 0.4, "all of them")
eq(#model.flat({}, 0.3), 1, "at least one channel")
near(model.step(0.5, 0.05), 0.55, "up")
eq(model.step(0.98, 0.05), 1, "not over the full")
eq(model.step(1.3, 0.05), 1.3, "a higher one is not cut")
near(model.step(1.3, -0.05), 1.25, "but it goes down")
eq(model.step(0.02, -0.05), 0, "not under silence")
local function icons(dev)
    local icon, under = model.icon(dev)
    return tostring(icon) .. " " .. tostring(under)
end
eq(icons(nil), "nil audio-volume-muted", "no sound")
eq(icons({volumes = {0.5}, muted = true}), "audio-volume-muted nil", "muted")
eq(icons({volumes = {0.001}}), "audio-volume-muted nil", "nothing")
eq(icons({volumes = {0.2}}), "audio-volume-low audio-volume-high", "low")
eq(icons({volumes = {0.5}}), "audio-volume-medium audio-volume-high", "medium")
eq(icons({volumes = {1}}), "audio-volume-high nil", "high")
eq(model.clean("a\nb"), "a b", "a name with a new line")
eq(model.percent(0.456), 46, "percent")
model.run({"/nonexistent-program"}, function(output, why)
    eq(output, nil, "no program")
    eq(why, "/nonexistent-program failed", "why")
    done()
end)
)LUA"));
}

TEST_F(VolumeTest, the_window_is_a_mixer_with_the_devices)
{
    EXPECT_TRUE(run(R"LUA(
local view = require("view")
local chosen, selected
local ui = {on = {choose = function(kind) chosen = kind end,
    select = function(dev) selected = dev.id end}, balance_of = function() return 0.5 end}
local out = {kind = "sink", id = "a", label = "Speaker", volumes = {0.5, 0.25}, default = true}
local mic = {kind = "source", id = "m", label = "Mic", volumes = {1, 1}, muted = true, default = true}
local other = {kind = "sink", id = "b", label = "HDMI", volumes = {1, 1}}
local state = {output = out, input = mic, outputs = {out, other}, inputs = {mic}, can_select = true,
    streams = {{kind = "stream", id = "1", label = "Player", volumes = {1, 1}}},
    controls = {{kind = "control", id = "PCM,0", label = "PCM", volumes = {1, 1}, can_mute = false}}}
local window = view.popup(state, nil, ui)
eq(window.value, "50%", "the value")
eq(window.subtitle, "Speaker", "the output")
local main = window.sections[1].faders
near(main[1].balance, -0.5, "the balance of the output")
yes(main[1].on_balance, "it can be moved")
eq(main[2].balance, nil, "only the output has it")
eq(main[2].icon, "audio-input-microphone", "the icon of the microphone")
eq(main[2].muted, true, "muted")
eq(window.sections[2].heading, "Applications", "programs")
eq(#main, 3, "the other control stands beside them")
eq(main[3].divider, true, "after a line")
eq(main[2].divider, nil, "no line between the main ones")
eq(main[3].on_mute, nil, "a control without a switch")
eq(#window.sections, 2, "no list of devices before it is asked for")
eq(main[1].tooltip, "Speaker", "the device over its name")
eq(main[2].tooltip, "Mic", "and of the microphone")
eq(main[2].on_label, nil, "one microphone: nothing to choose")
main[1].on_label()
eq(chosen, "output", "the name opens the list")
ui.chooser = "output"
local list = view.popup(state, nil, ui).sections[2]
eq(list.heading, "Output device", "the list under the faders")
eq(list.rows[1].marked, true, "the one in use")
eq(list.rows[2].marked, false, "the other one")
chosen = nil
list.rows[1].on_click()
eq(chosen, "output", "the one in use only closes the list")
list.rows[2].on_click()
eq(selected, "b", "the other one is chosen")
state.can_select = false
window = view.popup(state, nil, ui)
yes(window.sections[1].faders[1].on_label, "the devices can still be seen")
ui.chooser = "output"
list = view.popup(state, nil, ui).sections[2]
eq(list.rows[2].on_click, nil, "no choice")
yes(list.rows[1].on_click, "the list can be closed")
state.can_select, ui.chooser = true, nil
state.output = nil
eq(view.popup(state, nil, ui).sections[2].heading, "Output device", "no output in use: the list")
state.output = out
out.volumes, out.muted = {0, 0}, true
window = view.popup(state, nil, ui)
eq(window.value, "Muted", "muted output")
eq(window.sections[1].faders[1].balance, 0.5, "the balance that silence had")
window = view.popup({outputs = {}, inputs = {}, streams = {}, controls = {}}, nil, ui)
eq(window.sections[1].rows[1].label, "No sound device", "nothing")
window = view.popup({outputs = {}, inputs = {}, streams = {}, controls = state.controls}, nil, ui)
eq(window.sections[2].heading, "Other controls", "alone they have their name")
eq(window.sections[2].faders[1].divider, nil, "and no line")
local many = {}
for i = 1, 30 do
    many[i] = {kind = "control", id = "c" .. i, label = "C" .. i, volumes = {1}}
end
state.controls = many
eq(#view.popup(state, nil, ui).sections[1].faders, 24, "as many as a section takes")
window = view.popup(nil, "pactl failed", {message = "m"})
eq(window.subtitle, "Not Available", "no sound")
eq(window.sections[2].rows[1].label, "pactl failed", "why")
eq(view.popup(nil, nil, ui).sections[1].rows[1].label, "Reading the mixer…", "not known yet")
local osd = view.osd(nil)
eq(osd.text, "No sound", "osd without sound")
eq(osd.level, nil, "no bar")
osd = view.osd({volumes = {1.2}, muted = false})
eq(osd.level, 1, "the bar is full")
eq(osd.text, "120%", "the number is not")
eq(view.panel(out, {percent = true}).text, "0%", "the percent of the panel")
done()
)LUA"));
}

TEST_F(VolumeTest, pactl_is_read)
{
    EXPECT_TRUE(run(R"LUA(
local pactl = require("pactl")
local state = pactl.parse(json("pactl-info.json"), json("pactl-sinks.json"),
    json("pactl-sources.json"), json("pactl-inputs.json"))
eq(#state.outputs, 2, "the unplugged HDMI is not offered")
eq(state.output.label, "Built-in Audio Analog Stereo", "the output in use")
near(state.output.volumes[1], 0.5, "left")
near(state.output.volumes[2], 0.25, "right")
eq(state.outputs[2].muted, true, "muted headphones")
eq(#state.inputs, 1, "no monitor")
near(state.input.volumes[1], 0.75, "microphone")
eq(#state.streams, 2, "programs")
eq(state.streams[1].label, "Firefox", "by the application")
eq(state.streams[1].id, "101", "its number as pactl takes it")
eq(state.streams[2].label, "beep", "or by what it plays")
eq(#state.streams[2].volumes, 1, "mono")
local wrapped = pactl.parse(json("pactl-info.json"), {}, {}, {sink_inputs = json("pactl-inputs.json")})
eq(#wrapped.streams, 2, "a list in an object")
eq(wrapped.output, nil, "no output")
local odd = pactl.parse({}, {{name = "x", volume = {b = {value = 65536}, a = {value = 0}}}}, {}, nil)
eq(odd.outputs[1].volumes[2], 1, "without a channel map")
eq(odd.outputs[1].label, "x", "without a description")
done()
)LUA"));
}

TEST_F(VolumeTest, the_objects_of_pipewire_are_read)
{
    EXPECT_TRUE(run(R"LUA(
local wp = require("wp")
local state = wp.parse(json("pw-dump.json"))
eq(#state.outputs, 2, "the speaker and the virtual one, no empty socket")
eq(state.output.label, "Card Speaker", "the output in use")
eq(state.output.id, "57", "its number as wpctl takes it")
near(state.output.volumes[1], 0.5, "the cube root of the left")
near(state.output.volumes[2], 0.25, "and of the right")
eq(state.output.route.card, 53, "its card")
eq(state.output.route.index, 3, "its route")
eq(state.outputs[2].route, nil, "a virtual one has none")
near(state.outputs[2].volumes[1], 0.3, "virtual volume")
near(state.input.volumes[1], 0.8, "the route of the microphone")
eq(state.input.muted, true, "and its mute")
eq(#state.streams, 1, "the program that plays, not the one that records")
eq(state.streams[1].label, "Player", "its name")
local dev = wp.parse_volume("Volume: 0,38 [MUTED]\n")
near(dev.volumes[1], 0.38, "a comma")
eq(dev.muted, true, "muted")
eq(wp.parse_volume("nothing"), nil, "no volume")
eq(#wp.parse({}).outputs, 0, "nothing at all")
done()
)LUA"));
}

TEST_F(VolumeTest, the_controls_of_alsa_are_read)
{
    EXPECT_TRUE(run(R"LUA(
local alsa = require("alsa")
local state = alsa.parse(fixture("amixer.txt"))
eq(state.output.label, "Master", "the main control")
eq(state.output.default, true, "in use")
near(state.output.volumes[1], 0.5, "left")
near(state.output.volumes[2], 0.25, "right")
eq(state.output.muted, false, "on")
eq(state.output.side, "playback", "its playback side")
eq(state.input.id, "Capture,0", "the capture")
eq(state.input.label, "Microphone", "named for the user")
local mic = alsa.parse("Simple mixer control 'Mic',0\n  Capabilities: pvolume pswitch cvolume cswitch\n"
    .. "  Mono: Playback 1 [10%] [on] Capture 2 [20%] [on]\n")
yes(mic.input.kind ~= mic.controls[1].kind, "the microphone is not its own playback")
eq(state.input.muted, true, "off")
near(state.input.volumes[2], 0.62, "its level")
eq(#state.controls, 3, "PCM, Mic and Beep")
eq(state.controls[1].can_mute, false, "PCM has no switch")
eq(state.controls[2].muted, true, "the playback of the microphone is off")
near(state.controls[2].volumes[1], 0, "and silent")
eq(state.controls[3].label, "Beep 1", "a second one of a name")
eq(state.controls[3].side, nil, "one volume for both sides")
eq(#alsa.parse("").controls, 0, "nothing")
local pcm = alsa.parse("Simple mixer control 'PCM',0\n  Capabilities: pvolume\n  Mono: Playback 1 [40%]\n")
eq(pcm.output.label, "PCM", "without a Master")
done()
)LUA"));
}

TEST_F(VolumeTest, the_mixer_of_freebsd_is_read)
{
    EXPECT_TRUE(run(R"LUA(
local mixer = require("mixer")
local state = mixer.parse(fixture("mixer.txt"))
eq(#state.outputs, 2, "two cards")
eq(state.outputs[1].default, true, "the one in use")
eq(state.outputs[2].label, "USB audio (HDMI)", "a name with brackets")
eq(state.output.label, "Generic (0x1af40022) (Analog)", "its name")
eq(state.output.id, "pcm0.vol", "the main control")
near(state.output.volumes[2], 0.25, "right")
eq(state.output.muted, false, "on")
eq(state.input.control, "rec", "the recording level")
eq(state.input.muted, true, "muted")
eq(#state.controls, 2, "pcm and line")
eq(state.can_select, true, "the card can be chosen")
local mic = mixer.parse("pcm3:mixer: <A> on x (play)\n    mic = 0.10:0.10 pbk\n")
eq(mic.input, nil, "the playback of the microphone is not the recording")
eq(mic.controls[1].control, "mic", "it is another control")
eq(mixer.parse("").output, nil, "no card")
done()
)LUA"));
}

TEST_F(VolumeTest, the_mixer_of_netbsd_is_read)
{
    EXPECT_TRUE(run(R"LUA(
local netbsd = require("netbsd")
local state = netbsd.parse(fixture("mixerctl.txt"), fixture("audiocfg.txt"))
near(state.output.volumes[1], 222 / 255, "left")
near(state.output.volumes[2], 111 / 255, "right")
eq(state.output.muted, false, "on")
eq(state.output.label, "audio0 @ hdafg0: vendor 1af4 product 0022", "the card in use")
eq(state.input, nil, "the playback of the microphone is not the recording")
eq(#state.controls, 2, "the line and the microphone; a choice is no volume")
eq(state.controls[1].label, "Line playback", "it is the playback of the line")
eq(state.controls[1].tooltip, "inputs.line", "the name of the system")
eq(state.controls[2].label, "Mic playback", "and of the microphone")
local named = netbsd.parse("inputs.cd=1 volume\ninputs.dac=1 volume\noutputs.master=1 volume\n"
    .. "outputs.surround=1 volume\ninputs.mix.mic=1 volume\n")
eq(named.controls[1].label, "CD playback", "an abbreviation")
eq(named.controls[2].label, "DAC playback", "another one")
eq(named.controls[3].label, "outputs.surround", "no input: as it is")
eq(named.controls[3].tooltip, nil, "its name is said as it is")
eq(named.controls[4].label, "inputs.mix.mic", "a longer name too")
local view = require("view")
eq(view.popup(state, nil, {balance_of = function() end, on = {}}).sections[1].faders[2].tooltip,
    "inputs.line", "over the name")
eq(state.controls[1].muted, true, "muted")
eq(state.controls[2].can_mute, false, "no switch")
eq(state.output.delta, 3, "the steps of the card")
local old = netbsd.parse("inputs.dac=192 volume delta=32\nrecord.record=128 volume\n")
eq(old.output.id, "inputs.dac", "a card without outputs")
eq(old.input.id, "record.record", "what records")
eq(#state.outputs, 2, "two cards")
eq(state.can_select, true, "one of the two cards")
eq(netbsd.parse("outputs.master=1 volume\n", "0: [*] audio0 @ x\n").can_select, false, "one card")
eq(netbsd.parse("", nil).output, nil, "nothing")
-- a card in use that has no volume: the others can still be chosen
local cards = fixture("audiocfg.txt")
local silent = netbsd.parse("", cards)
eq(silent.output, nil, "no volume")
eq(silent.can_select, true, "but a choice")
local rows = view.popup(silent, nil, {balance_of = function() end, on = {}}).sections
eq(rows[#rows].heading, "Output device", "the cards are listed")
yes(rows[#rows].rows[2].on_click, "and the other one can be chosen")
local model = require("model")
model.run = function(argv, answer) answer(argv[1] == "audiocfg" and cards or "") end
netbsd.read(function(read, why)
    eq(why, nil, "no error")
    eq(#read.outputs, 2, "the list is kept")
end)
model.run = function(argv, answer) answer(argv[1] == "audiocfg" and "0: [*] audio0 @ x\n" or "") end
netbsd.read(function(_, why)
    eq(why, "No sound card with a volume", "a single card without one")
end)
done()
)LUA"));
}

TEST_F(VolumeTest, the_mixer_of_openbsd_is_read)
{
    EXPECT_TRUE(run(R"LUA(
local sndio = require("sndio")
local state = sndio.parse(fixture("sndioctl.txt"), fixture("sndioctl-devices.txt"))
near(state.output.volumes[1], 0.5, "left")
near(state.output.volumes[2], 0.25, "right")
eq(state.output.muted, false, "on")
eq(state.output.label, "USB Headset", "the device in use")
eq(state.input.muted, true, "muted microphone")
eq(#state.streams, 2, "programs")
eq(state.streams[1].label, "mpv0", "their names")
eq(state.streams[1].can_mute, false, "no switch")
eq(#state.controls, 1, "another control")
eq(#state.outputs, 2, "two devices")
eq(state.outputs[2].default, true, "the second one")
eq(#sndio.parse("output.level=0.5\n").outputs, 0, "no choice")
local bare = sndio.parse_choices("server.device=0,1(USB)\n")
eq(#bare, 2, "one without a name")
eq(bare[1].label, "Device 0", "it gets one")
eq(bare[2].label, "USB", "the other keeps it")
done()
)LUA"));
}

// the lines are what the programs write (PipeWire 1.6, sndioctl.c, monitor.c)
TEST_F(VolumeTest, only_the_lines_that_tell_of_a_change_count)
{
    EXPECT_TRUE(run(R"LUA(
local argv, changed = require("pactl").watch()
eq(argv[#argv], "subscribe", "the monitor of pactl")
yes(changed("Event 'change' on sink #51"), "an output")
yes(changed("Event 'change' on source #51"), "an input")
yes(changed("Event 'new' on sink-input #82"), "a program that plays")
yes(changed("Event 'change' on server #4294967295"), "the default device")
yes(changed("Event 'change' on card #1"), "a card")
yes(not changed("Event 'new' on client #66"), "every run of pactl")
yes(not changed("Event 'new' on source-output #3"), "a recording")
yes(not changed("rubbish"), "something else")

argv, changed = require("wp").watch()
eq(argv[1], "pw-mon", "the monitor of PipeWire")
local function object(event, id, kind)
    local any = false
    for _, line in ipairs({event .. ":", "\tid: " .. id, "\tpermissions: rwxm-",
            kind and "\ttype: PipeWire:Interface:" .. kind .. " (version 3)" or ""}) do
        any = changed(line) or any
    end
    return any
end
yes(not object("added", 54, "Client"), "a run of wpctl")
yes(not object("removed", 54), "and its end")
yes(object("added", 56, "Node"), "a program that plays")
yes(object("changed", 48, "Node"), "a volume")
yes(object("changed", 44, "Device"), "a route")
yes(not object("changed", 41, "Port"), "a port")
yes(object("removed", 56), "the program ended")
yes(not object("removed", 56), "it is forgotten")

argv, changed = require("alsa").watch()
eq(argv[2], "monitor", "alsactl")
yes(changed("node hw:0, #1 (2,0,0,Master Playback Volume,0) VALUE"), "a control")
yes(not changed("Ready to listen..."), "the start")

argv, changed = require("sndio").watch()
eq(table.concat(argv, " "), "sndioctl -v -m", "the monitor of sndioctl")
yes(changed("output.level=0.500"), "a control")
yes(not changed(""), "nothing")

eq(require("mixer").watch, nil, "FreeBSD has none")
eq(require("netbsd").watch, nil, "nor NetBSD")
done()
)LUA"));
}

TEST_F(VolumeTest, the_changes_on_the_bsd_systems)
{
    program("mixer", "case \"$*\" in\n"
                     "  *pcm9*) echo 'cannot set default unit' >&2 ;;\n"
                     "  *) echo 'x: 0 -> 1' ;;\n"
                     "esac\n");
    program("mixerctl", "case \"$*\" in\n"
                        "  *bogus*) echo 'Bad enum value' >&2 ;;\n"
                        "  *) echo 'x: 0 -> 1' ;;\n"
                        "esac\n");
    program("sndioctl", "");
    program("audiocfg", "case \"$*\" in\n"
                        "  *9) exit 1 ;;\n"
                        "esac\n");
    const EnvVar path("PATH", with_first(bin));
    EXPECT_TRUE(run(R"LUA(
local mixer, sndio, netbsd = require("mixer"), require("sndio"), require("netbsd")
local card = {card = "pcm1", control = "vol", id = "pcm1.vol"}
local out = {id = "output", units = {"0", "1"}}
local master = {id = "outputs.master"}
local steps = {
    function(d) mixer.set_volume(card, {0.5, 0.25}, d) end,
    function(d) mixer.set_volume(card, {1.4}, d) end,
    function(d) mixer.set_mute(card, true, d) end,
    function(d) mixer.set_default({id = "pcm1"}, nil, d) end,
    function(d) sndio.set_volume(out, {0.5, 0.25}, d) end,
    function(d) sndio.set_volume(out, {0.5, 0.5}, d) end,
    function(d) sndio.set_mute(out, false, d) end,
    function(d) sndio.set_default({id = "1"}, nil, d) end,
    function(d) netbsd.set_volume(master, {1, 0.5}, d) end,
    function(d) netbsd.set_mute(master, true, d) end,
    function(d) netbsd.set_default({id = "1"}, nil, d) end,
    -- a step of the wheel that is smaller than the one of the card
    function(d) netbsd.set_volume({id = "coarse", raw = {192}, delta = 32}, {205 / 255}, d) end,
    function(d) netbsd.set_volume({id = "coarse", raw = {192}, delta = 32}, {180 / 255}, d) end,
    -- both programs end with the status 0 when they fail
    function(d)
        mixer.set_default({id = "pcm9"}, nil, function(why)
            eq(why, "Only the administrator may change the device", "not the administrator")
            netbsd.set_mute({id = "bogus"}, true, function(problem)
                eq(problem, "mixerctl did not change it", "a refused value")
                netbsd.set_default({id = "9"}, nil, function(refused)
                    eq(refused, "Only the administrator may change the device", "audiocfg")
                    d()
                end)
            end)
        end)
    end,
}
local index = 0
local function nexts(problem)
    eq(problem, nil, "step " .. index)
    index = index + 1
    if steps[index] then
        return steps[index](nexts)
    end
    done()
end
nexts()
)LUA"));
    const std::string log = written();
    for (const char* wanted :
         {"mixer -f /dev/mixer1 vol.volume=0.50:0.25\n",
          "mixer -f /dev/mixer1 vol.volume=1.00:1.00\n",
          "mixer -f /dev/mixer1 vol.mute=on\n", "mixer -d pcm1\n",
          "sndioctl -q output[0].level=0.500 output[1].level=0.250\n",
          "sndioctl -q output.level=0.500\n", "sndioctl -q output.mute=0\n",
          "sndioctl -q server.device=1\n",
          "mixerctl -w outputs.master=255,128\n",
          "mixerctl -w outputs.master.mute=on\n", "audiocfg default 1\n",
          "mixerctl -w coarse=224\n", "mixerctl -w coarse=160\n"}) {
        EXPECT_NE(log.find(wanted), std::string::npos) << wanted << log;
    }
}

#ifdef __FreeBSD__
TEST_F(VolumeTest, the_wheel_changes_the_volume_of_freebsd)
{
    program("pactl", "exit 1\n");
    program("mixer", "case \"$*\" in\n"
                     "  -a) /bin/cat \"$F/mixer.txt\" ;;\n"
                     "esac\n");
    const EnvVar path("PATH", with_first(bin));
    const ::Window button = start();
    ASSERT_TRUE(wait_for("mixer -a"));
    wait(100ms);
    wheel(button, Button4);
    EXPECT_TRUE(wait_for("mixer -f /dev/mixer0 vol.volume=0.55:"));
}
#endif

#ifdef __OpenBSD__
TEST_F(VolumeTest, the_wheel_changes_the_volume_of_openbsd)
{
    program("sndioctl", "case \"$*\" in\n"
                        "  -v) /bin/cat \"$F/sndioctl.txt\" ;;\n"
                        "  -i*) /bin/cat \"$F/sndioctl-devices.txt\" ;;\n"
                        "esac\n");
    const EnvVar path("PATH", with_first(bin));
    const ::Window button = start();
    ASSERT_TRUE(wait_for("sndioctl -i server.device"));
    wait(100ms);
    wheel(button, Button4);
    EXPECT_TRUE(wait_for("output[0].level=0.550 output[1].level=0.275"));
}
#endif

#ifdef __NetBSD__
TEST_F(VolumeTest, the_wheel_changes_the_volume_of_netbsd)
{
    program("mixerctl", "case \"$*\" in\n"
                        "  *-v) /bin/cat \"$F/mixerctl.txt\" ;;\n"
                        "esac\n");
    program("audiocfg", "/bin/cat \"$F/audiocfg.txt\"\n");
    const EnvVar path("PATH", with_first(bin));
    const ::Window button = start();
    ASSERT_TRUE(wait_for("audiocfg list"));
    wait(100ms);
    wheel(button, Button4);
    EXPECT_TRUE(wait_for("mixerctl -w outputs.master=235,117"));
}
#endif

#ifdef __linux__

TEST_F(VolumeTest, the_wheel_over_the_icon_changes_the_volume_and_shows_it)
{
    pactl();
    const EnvVar path("PATH", with_first(bin));
    const ::Window button = start();
    ASSERT_TRUE(wait_for("list sinks"));
    wait(100ms);
    wheel(button, Button4);
    ASSERT_TRUE(wait_for("set-sink-volume "
                         "alsa_output.pci-0000_00_1f.3.analog-stereo 36045 "
                         "18022\n"));
    ASSERT_FALSE(shown.empty());
    EXPECT_EQ(shown.back().text, "55%");
    EXPECT_EQ(shown.back().icon, "audio-volume-medium");
}

TEST_F(VolumeTest, the_keys_change_the_volume_and_mute_and_show_it)
{
    pactl();
    const EnvVar path("PATH", with_first(bin));
    start();
    ASSERT_TRUE(wait_for("list sinks"));
    wait(100ms);
    ASSERT_EQ(keys.grabbed.size(), 4u);

    ASSERT_TRUE(keys.press("XF86AudioRaiseVolume"));
    ASSERT_TRUE(wait_for("set-sink-volume "
                         "alsa_output.pci-0000_00_1f.3.analog-stereo 36045 "
                         "18022\n"));
    ASSERT_FALSE(shown.empty());
    EXPECT_EQ(shown.back().text, "55%");
    // the fake system says 50 % again when it is read after the change
    wait(300ms);
    ASSERT_TRUE(keys.press("XF86AudioLowerVolume"));
    ASSERT_TRUE(wait_for("analog-stereo 29491 14746\n"));
    EXPECT_EQ(shown.back().text, "45%");

    wait(100ms);
    ASSERT_TRUE(keys.press("XF86AudioMute"));
    ASSERT_TRUE(wait_for("set-sink-mute "
                         "alsa_output.pci-0000_00_1f.3.analog-stereo 1\n"));
    EXPECT_EQ(shown.back().text, "Muted");

    ASSERT_TRUE(keys.press("XF86AudioMicMute"));
    ASSERT_TRUE(wait_for("set-source-mute "
                         "alsa_input.pci-0000_00_1f.3.analog-stereo 1\n"));
    EXPECT_EQ(shown.back().text, "Microphone off");
    EXPECT_EQ(shown.back().icon_under, "audio-input-microphone");

    running->stop();
    EXPECT_TRUE(keys.grabbed.empty()) << "the keys go with the plugin";
}

TEST_F(VolumeTest, the_keys_only_show_what_the_system_changed)
{
    key_mode = "show";
    pactl();
    const EnvVar path("PATH", with_first(bin));
    start();
    ASSERT_TRUE(wait_for("list sinks"));
    wait(100ms);
    ASSERT_TRUE(keys.press("XF86AudioRaiseVolume"));
    ASSERT_TRUE(loop.run_until([&] { return !shown.empty(); }));
    EXPECT_EQ(shown.back().text, "50%");
    ASSERT_TRUE(keys.press("XF86AudioMicMute"));
    ASSERT_TRUE(loop.run_until(
            [&] { return shown.back().text == "Microphone on"; }));
    EXPECT_EQ(written().find("set-"), std::string::npos) << written();
}

TEST_F(VolumeTest, a_held_mute_key_mutes_once)
{
    pactl();
    const EnvVar path("PATH", with_first(bin));
    start();
    ASSERT_TRUE(wait_for("list sinks"));
    wait(100ms);
    ASSERT_TRUE(keys.press("XF86AudioMute"));
    ASSERT_TRUE(wait_for("set-sink-mute "
                         "alsa_output.pci-0000_00_1f.3.analog-stereo 1\n"));
    for (int i = 0; i < 3; ++i) { // the repeats, later than any wait
        wait(400ms);
        ASSERT_TRUE(keys.press("XF86AudioMute", true));
    }
    wait(300ms);
    const std::string made = written();
    EXPECT_EQ(made.find("set-sink-mute"), made.rfind("set-sink-mute")) << made;
}

TEST_F(VolumeTest, two_quick_presses_of_mute_leave_it_as_it_was)
{
    pactl("sleep 0.2"); // the answers come late
    const EnvVar path("PATH", with_first(bin));
    start();
    ASSERT_TRUE(wait_for("list sinks"));
    wait(100ms);
    ASSERT_TRUE(keys.press("XF86AudioMute"));
    ASSERT_TRUE(keys.press("XF86AudioMute"));
    ASSERT_TRUE(loop.run_until([&] { return !shown.empty(); }));
    wait(500ms);
    EXPECT_EQ(written().find("set-sink-mute"), std::string::npos) << written();
    EXPECT_EQ(shown.back().text, "50%");
}

TEST_F(VolumeTest, on_openbsd_the_keys_only_show_it_by_default)
{
    const EnvVar path("PATH", with_first(bin));
    start("tiny.platform = 'openbsd'\n");
    ASSERT_EQ(keys.grabbed.size(), 4u);
    ASSERT_TRUE(keys.press("XF86AudioRaiseVolume"));
    ASSERT_TRUE(loop.run_until([&] { return !shown.empty(); }));
    EXPECT_EQ(written().find("sndioctl -q"), std::string::npos) << written();
}

TEST_F(VolumeTest, the_keys_can_be_left_to_other_programs)
{
    key_mode = "no";
    pactl();
    const EnvVar path("PATH", with_first(bin));
    start();
    ASSERT_TRUE(wait_for("list sinks"));
    EXPECT_TRUE(keys.grabbed.empty());
}

TEST_F(VolumeTest, a_key_that_another_program_has_is_told)
{
    keys.refuse = true;
    pactl();
    const EnvVar path("PATH", with_first(bin));
    start();
    ASSERT_TRUE(wait_for("list sinks"));
    EXPECT_TRUE(logged("the key XF86AudioMute is not taken: another program "
                       "has the key"));
}

TEST_F(VolumeTest, quick_steps_of_the_wheel_are_added_up)
{
    pactl("sleep 0.3"); // a change takes a while
    const EnvVar path("PATH", with_first(bin));
    const ::Window button = start();
    ASSERT_TRUE(wait_for("list sinks"));
    wait(100ms);
    wheel(button, Button5);
    ASSERT_TRUE(wait_for("set-sink-volume"));
    for (int i = 0; i < 3; ++i) {
        wheel(button, Button5);
    }
    // 50 % - 4 * 5 %, the right channel half of it
    ASSERT_TRUE(wait_for("analog-stereo 19661 9830\n"));
    EXPECT_EQ(shown.back().text, "30%");
    // only the newest of the waiting changes was made
    EXPECT_EQ(written().find("analog-stereo 26214"), std::string::npos);
}

TEST_F(VolumeTest, the_wheel_is_not_lost_with_a_look_that_is_forgotten)
{
    // the first answer comes late
    program("pactl",
            "case \"$*\" in\n"
            "  *info) if [ ! -e \"$0.seen\" ]; then : >\"$0.seen\"; "
            "/bin/sleep 5; fi; /bin/cat \"$F/pactl-info.json\" ;;\n"
            "  *'list sinks') /bin/cat \"$F/pactl-sinks.json\" ;;\n"
            "  *'list sources') /bin/cat \"$F/pactl-sources.json\" ;;\n"
            "  *'list sink-inputs') /bin/cat "
            "\"$F/pactl-inputs.json\" ;;\n"
            "esac\n");
    const EnvVar path("PATH", with_first(bin));
    // a clock that jumps, as after a sleep of the computer
    const ::Window button = start("local clock = 0\n"
                                  "os.time = function() clock = clock + 100 "
                                  "return clock end\n");
    ASSERT_TRUE(wait_for("pactl -f json info"));
    wheel(button, Button4);
    open(button); // another look, the first one is forgotten
    EXPECT_TRUE(wait_for("set-sink-volume"));
}

TEST_F(VolumeTest, on_freebsd_no_sound_server_is_started_to_read_the_mixer)
{
    program("pactl", "exit 0\n");
    program("pgrep", "exit 1\n");
    const EnvVar path("PATH", with_first(bin));
    EXPECT_TRUE(run(R"LUA(
tiny.platform = "freebsd"
require("pactl").read(function(state, why)
    eq(state, nil, "nothing is read")
    eq(why, "No PulseAudio server runs", "why")
    done()
end)
)LUA"));
    EXPECT_EQ(written().find("pactl "), std::string::npos);
}

TEST_F(VolumeTest, the_balance_comes_back_after_silence)
{
    // the fake keeps saying 50 % and 25 %, so the steps are made while the
    // change before them runs
    pactl("sleep 0.5");
    const EnvVar path("PATH", with_first(bin));
    const ::Window button = start();
    ASSERT_TRUE(wait_for("list sinks"));
    wait(100ms);
    wheel(button, Button5);
    ASSERT_TRUE(wait_for("set-sink-volume"));
    for (int i = 0; i < 9; ++i) {
        wheel(button, Button5); // down to silence
    }
    wheel(button, Button4);
    wheel(button, Button4);
    ASSERT_FALSE(shown.empty());
    EXPECT_EQ(shown.back().text, "10%");
    ASSERT_TRUE(wait_for("analog-stereo 6554 3277\n"));
}

TEST_F(VolumeTest, the_window_mutes_and_chooses_the_output)
{
    pactl();
    const EnvVar path("PATH", with_first(bin));
    const ::Window button = start();
    ASSERT_TRUE(wait_for("list sinks"));
    wait(100ms);
    const ::Window window = open(button);
    ASSERT_NE(window, static_cast<::Window>(None));
    ASSERT_TRUE(wait_for("list sink-inputs"));
    wait(200ms);
    type_key(window, XK_Tab);    // the name of the output
    type_key(window, XK_Return); // the list of the outputs
    type_key(window, XK_Tab);    // the level of the output
    type_key(window, XK_m);
    ASSERT_TRUE(wait_for("set-sink-mute "
                         "alsa_output.pci-0000_00_1f.3.analog-stereo 1\n"));
    type_key(window, XK_Tab); // its balance
    type_key(window, XK_Home);
    ASSERT_TRUE(wait_for("analog-stereo 32768 32768\n"));
    wait(200ms);
    // the mute, the level and the mute of the microphone, then the list
    for (int i = 0; i < 5; ++i) {
        type_key(window, XK_Tab); // to the other output
    }
    type_key(window, XK_Return);
    EXPECT_TRUE(wait_for("set-default-sink bluez_output.00_11_22_33_44_55.1"));
    EXPECT_TRUE(
            wait_for("move-sink-input 102 bluez_output.00_11_22_33_44_55.1"));
}

TEST_F(VolumeTest, pipewire_without_pactl_is_changed_channel_by_channel)
{
    program("pactl", "exit 1\n");
    program("wpctl", "echo 'Volume: 0.50'\n");
    program("pw-dump", "case \"$*\" in\n"
                       "  *Node) /bin/cat \"$F/pw-dump.json\" ;;\n"
                       "  *) echo '[]' ;;\n"
                       "esac\n");
    program("pw-cli", "");
    const EnvVar path("PATH", with_first(bin));
    const ::Window button = start();
    ASSERT_TRUE(wait_for("wpctl get-volume"));
    wait(100ms);
    wheel(button, Button4);
    // 0.55 and 0.275, cubed
    EXPECT_TRUE(wait_for("pw-cli set-param 53 Route { \"index\": 3, "
                         "\"device\": 3, \"props\": { \"channelVolumes\": "
                         "[ 0.166375, 0.020797 ] }, \"save\": true }\n"));
}

TEST_F(VolumeTest, alsa_is_used_when_there_is_no_sound_server)
{
    program("pactl", "exit 1\n");
    program("wpctl", "exit 1\n");
    program("amixer", "case \"$*\" in\n"
                      "  *scontents) /bin/cat \"$F/amixer.txt\" ;;\n"
                      "esac\n");
    const EnvVar path("PATH", with_first(bin));
    const ::Window button = start();
    ASSERT_TRUE(wait_for("amixer -M scontents"));
    wait(100ms);
    wheel(button, Button4);
    EXPECT_TRUE(wait_for("amixer -M -q sset Master,0 playback 55%,28%\n"));
}

TEST_F(VolumeTest, a_failed_change_is_told_and_the_system_is_read_again)
{
    pactl("exit 1");
    const EnvVar path("PATH", with_first(bin));
    const ::Window button = start();
    ASSERT_TRUE(wait_for("list sinks"));
    wait(100ms);
    wheel(button, Button4);
    ASSERT_TRUE(wait_for("set-sink-volume"));
    const size_t at = written().find("set-sink-volume");
    EXPECT_TRUE(loop.run_until([&] {
        return written().find("list sinks", at) != std::string::npos;
    }));
}

TEST_F(VolumeTest, a_change_made_elsewhere_is_seen_at_once)
{
    // the monitor waits for a file and then tells of a change
    const fs::path touch = root / "changed";
    program("pactl",
            "case \"$*\" in\n"
            "  subscribe) while [ ! -e \"" +
                    touch.string() +
                    "\" ]; do sleep 0.02; done\n"
                    "    echo \"Event 'change' on sink #1\"; exec sleep 30 ;;\n"
                    "  *info) /bin/cat \"$F/pactl-info.json\" ;;\n"
                    "  *'list sinks') /bin/cat \"$F/pactl-sinks.json\" ;;\n"
                    "esac\n");
    const EnvVar path("PATH", with_first(bin));
    start(); // the next look by the clock is a minute away
    ASSERT_TRUE(wait_for("pactl subscribe"));
    wait(200ms);
    const size_t before = written().size();
    std::ofstream(touch) << "";
    EXPECT_TRUE(loop.run_until([&] {
        return written().find("list sinks", before) != std::string::npos;
    }));
    wait(300ms);
}

TEST_F(VolumeTest, a_monitor_that_ended_is_not_started_again_at_once)
{
    pactl(); // `subscribe` ends at once
    const EnvVar path("PATH", with_first(bin));
    const ::Window button = start();
    ASSERT_TRUE(wait_for("pactl subscribe"));
    wait(200ms);
    wheel(button, Button4); // a change, and so another look
    ASSERT_TRUE(wait_for("set-sink-volume"));
    wait(300ms);
    const std::string log = written();
    EXPECT_EQ(log.find("pactl subscribe"), log.rfind("pactl subscribe")) << log;
}

TEST_F(VolumeTest, without_sound_the_icon_stays_and_the_window_says_why)
{
    fs::create_directories(root / "empty");
    const EnvVar path("PATH", (root / "empty").string());
    const ::Window button = start();
    wait(100ms);
    EXPECT_TRUE(attributes_of(button).map_state != IsUnmapped);
    wheel(button, Button4);
    ASSERT_TRUE(loop.run_until([&] { return !shown.empty(); }));
    EXPECT_EQ(shown.back().text, "No sound");
    EXPECT_NE(open(button), static_cast<::Window>(None));
    wait(100ms);
}

#endif // __linux__

#endif // TINY_HAVE_LUA
