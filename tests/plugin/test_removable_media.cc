#include "host_fixture.h"

#include <filesystem>
#include <fstream>
#include <memory>

#include "fake_bus.h"

#ifdef TINY_HAVE_LUA

// The removable media plugin is Lua. The first tests replace plugin.lua by a
// script that looks at the functions of udisks.lua (the state that the
// objects of UDisks make) and of view.lua (the window that a state gives) and
// wait for it to say that it is done. The others run the whole plugin on a bus
// without a daemon that plays UDisks, and xdg-open is a script that writes
// down how it was called.

namespace {

namespace fs = std::filesystem;

using tiny::dbus::Bus;
using tiny::dbus::BusType;
using tiny::dbus::Message;
using tiny::dbus::Value;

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
)LUA";

const char* const DRIVE = "org.freedesktop.UDisks2.Drive";
const char* const BLOCK = "org.freedesktop.UDisks2.Block";
const char* const FILESYSTEM = "org.freedesktop.UDisks2.Filesystem";
const char* const ROOT = "/org/freedesktop/UDisks2/";

//! The properties of an interface, the way UDisks sends them: variants
using Props = std::vector<std::pair<std::string, Value>>;

Value variant_of(Value value)
{
    return Value::variant(std::move(value));
}

class MediaTest : public HostTest {
  protected:
    void SetUp() override
    {
        source = "data/tiny-shell/plugins/removable-media";
        if (!fs::exists(source)) {
            GTEST_SKIP() << "run from the directory of the sources";
        }
        // the computer of the test has a bus, but not the one of this test
        services.connect_bus = [](BusType, std::string& error) {
            error = "no bus here";
            return std::unique_ptr<Bus>();
        };
    }

    void copy_plugin(const fs::path& dir, bool with_script = true)
    {
        for (const auto& entry : fs::directory_iterator(source)) {
            if (!with_script || entry.path().filename() != "plugin.lua") {
                fs::copy_file(entry.path(), dir / entry.path().filename(),
                              fs::copy_options::overwrite_existing);
            }
        }
    }

    //! Runs the script in the plugin; true when it said DONE and nothing FAIL
    bool run(const std::string& body)
    {
        tree.add("media", std::string(prelude) + body + "\ntiny.log('DONE')\n");
        copy_plugin(tree.path / "media");
        PluginHost host(services);
        host.apply(tree.find(), config);
        const bool finished =
                loop.run_until([&] { return logged("plugin media: DONE"); });
        for (const std::string& line : lines) {
            if (line.find("FAIL") != std::string::npos) {
                ADD_FAILURE() << line;
            }
        }
        EXPECT_EQ(host.error_of("media"), "");
        EXPECT_TRUE(finished) << "the script did not finish";
        if (!finished) {
            for (const std::string& line : lines) {
                ADD_FAILURE() << "log: " << line;
            }
        }
        host.stop();
        return finished;
    }

    fs::path source;
};

} // namespace

TEST_F(MediaTest, the_objects_of_udisks_make_the_drives_and_volumes)
{
    EXPECT_TRUE(run(R"LUA(
local udisks = require("udisks")
local P = "/org/freedesktop/UDisks2/"
local function drive(vendor, model, size, power, eject)
    return {["org.freedesktop.UDisks2.Drive"] = {Vendor = vendor, Model = model, Size = size,
        CanPowerOff = power, Ejectable = eject}}
end
local function volume(drive_path, label, size, mounts, hint_system, hint_ignore)
    return {
        ["org.freedesktop.UDisks2.Block"] = {Drive = drive_path, IdLabel = label, Size = size,
            IdType = "vfat", HintSystem = hint_system or false, HintIgnore = hint_ignore or false},
        ["org.freedesktop.UDisks2.Filesystem"] = {MountPoints = mounts or {}},
    }
end
local state = udisks.build({
    ["/"] = {},
    [P .. "drives/stick"] = drive("SanDisk", "Flash", 16000000000, true, false),
    [P .. "drives/disk"] = drive("", "Internal", 500000000000, false, false),
    [P .. "drives/empty"] = drive("Nobody", "Empty", 1, false, false),
    [P .. "drives/card"] = drive("", "", 0, false, true),
    [P .. "block_devices/sdb2"] = volume(P .. "drives/stick", "Zeta", 8000000000, {"/media/u/Zeta\0"}),
    [P .. "block_devices/sdb1"] = volume(P .. "drives/stick", "alpha", 8000000000),
    [P .. "block_devices/sda1"] = volume(P .. "drives/disk", "System", 500000000000, {"/\0"}, true),
    [P .. "block_devices/sdc1"] = volume(P .. "drives/disk", "Hidden", 1000, nil, false, true),
    [P .. "block_devices/loop0"] = volume("/", "Loop", 1000),
    [P .. "block_devices/sdd1"] = volume(P .. "drives/card", "", 31000000000),
    [P .. "block_devices/sde1"] = volume(P .. "drives/card", "x\n\27y", 1500000000),
    [P .. "block_devices/sdf1"] = volume(P .. "drives/card", "", 1500000000),
})
-- a system partition, an ignored one, a loop device (no drive) and a drive
-- without a volume are not shown
eq(#state.drives, 2, "two drives")
local card, stick = state.drives[1], state.drives[2]
eq(card.name, "Removable Drive", "a drive without a name or a size")
eq(stick.name, "SanDisk Flash", "vendor and model")
eq(stick.can_remove, true, "a USB disk can be switched off")
eq(stick.mounted, true, "one volume is mounted")
eq(#stick.mounts, 1, "the objects that are mounted")
eq(stick.mounts[1], P .. "block_devices/sdb2", "the mounted one")
eq(#stick.volumes, 2, "two volumes")
eq(stick.volumes[1].name, "alpha", "the volumes are sorted by name, case does not matter")
eq(stick.volumes[1].mount, nil, "not mounted")
eq(stick.volumes[2].mount, "/media/u/Zeta", "the zero at the end of the path is cut")
eq(stick.volumes[2].size_text, "8 GB", "the size")
eq(stick.volumes[1].type, "vfat", "the type")
eq(stick.volumes[1].path, P .. "block_devices/sdb1", "the object")
eq(card.can_remove, true, "a card is ejected")
eq(card.mounted, false, "a card that is not mounted")
eq(#card.volumes, 3, "three volumes")
eq(card.volumes[1].name, "1.5 GB Volume", "a volume without a label has its size")
eq(card.volumes[2].name, "31 GB Volume", "a volume without a label")
eq(card.volumes[3].name, "x y", "control characters of a label")
)LUA"));
}

TEST_F(MediaTest, the_names_of_devices_are_cleaned)
{
    EXPECT_TRUE(run(R"LUA(
local udisks = require("udisks")
eq(udisks.clean("a\nb\27c"), "a b c", "control characters")
eq(udisks.clean("  two   spaces "), "two spaces", "spaces")
eq(udisks.clean("na\195\175ve"), "naïve", "UTF-8 stays")
eq(udisks.clean("bad \200 byte"), "bad ? byte", "bytes that are not UTF-8")
eq(udisks.clean(""), nil, "nothing")
eq(udisks.clean("  \n "), nil, "only spaces")
eq(udisks.clean(nil), nil, "no text")
eq(udisks.clean(5), nil, "not a text")
eq(udisks.clean(string.rep("é", 60)), string.rep("é", 40) .. "…", "too long")
eq(udisks.size_text(16000000000), "16 GB", "gigabytes")
eq(udisks.size_text(1500000000), "1.5 GB", "one decimal under ten")
eq(udisks.size_text(512), "512 B", "bytes")
eq(udisks.size_text(2000000000000), "2 TB", "terabytes")
eq(udisks.size_text(999), "999 B", "just below a kilobyte")
eq(udisks.size_text(0), nil, "no size")
eq(udisks.size_text(nil), nil, "unknown size")
)LUA"));
}

TEST_F(MediaTest, a_mount_point_is_an_absolute_path)
{
    EXPECT_TRUE(run(R"LUA(
local udisks = require("udisks")
local P = "/org/freedesktop/UDisks2/"
local function one(points)
    local state = udisks.build({
        [P .. "drives/d"] = {["org.freedesktop.UDisks2.Drive"] = {}},
        [P .. "block_devices/b"] = {
            ["org.freedesktop.UDisks2.Block"] = {Drive = P .. "drives/d", IdLabel = "V"},
            ["org.freedesktop.UDisks2.Filesystem"] = {MountPoints = points},
        },
    })
    return state.drives[1].volumes[1].mount
end
eq(one({}), nil, "no mount point")
eq(one({"relative\0"}), nil, "a relative path is no mount point")
eq(one({"-option\0"}), nil, "nor is an option")
eq(one({"/a\0", "/b\0"}), "/a", "the first one")
eq(one({"x\0", "/b\0"}), "/b", "the first absolute one")
eq(one({"/no zero"}), "/no zero", "a path without the zero")
eq(one({5}), nil, "not a text")
eq(one(nil), nil, "nothing")
)LUA"));
}

TEST_F(MediaTest, the_reasons_of_a_failure_are_told_in_words)
{
    EXPECT_TRUE(run(R"LUA(
local udisks = require("udisks")
local function why(name, what) return udisks.explain({ok = false, error = name}, what) end
eq(udisks.explain({ok = true}), nil, "it worked")
eq(why("org.freedesktop.UDisks2.Error.DeviceBusy"), "A program uses it: close its files first", "busy")
eq(why("org.freedesktop.UDisks2.Error.NotAuthorizedCanObtain"),
   "Not allowed (is this the session at the computer?)", "not authorized")
eq(why("org.freedesktop.DBus.Error.AccessDenied"),
   "Not allowed (is this the session at the computer?)", "access denied")
eq(why("org.freedesktop.DBus.Error.NoReply"), "It took too long", "no reply")
eq(why("org.freedesktop.DBus.Error.Disconnected"), "The connection to the system bus is lost", "lost")
eq(why("org.freedesktop.DBus.Error.ServiceUnknown"), "The disk service (udisksd) does not answer", "no service")
eq(why("org.freedesktop.DBus.Error.UnknownObject"), "The device is not there any more", "gone")
eq(why("org.freedesktop.UDisks2.Error.Failed", "Could not do it"), "Could not do it", "what is given")
eq(why("org.freedesktop.UDisks2.Error.Failed"), "The change did not work", "else")
eq(why(nil), "The change did not work", "no name")
)LUA"));
}

TEST_F(MediaTest, the_menu_of_a_drive_tells_what_it_is_and_what_can_be_done)
{
    EXPECT_TRUE(run(R"LUA(
local view = require("view")
local calls = {}
local actions = {
    open = function(volume) calls[#calls + 1] = "open " .. volume.path end,
    remove = function(drive) calls[#calls + 1] = "remove " .. drive.path end,
}
local function texts(items)
    local list = {}
    for _, item in ipairs(items) do
        list[#list + 1] = item.text
    end
    return table.concat(list, " | ")
end

-- one volume: the name of the drive, what is known of the volume, Open, Eject
local drive = {path = "/d1", name = "SanDisk Flash", can_remove = true, mounted = true, volumes = {
    {path = "/v1", name = "PHOTOS", size_text = "8 GB", mount = "/media/a", read_only = true},
}}
local items = view.menu(drive, actions)
eq(texts(items), "SanDisk Flash | PHOTOS · 8 GB · Mounted · Read only | Open | Eject", "one volume")
eq(items[1].on_click, nil, "the name is only told")
eq(items[2].on_click, nil, "so is the volume")
items[3].on_click()
items[4].on_click()
eq(table.concat(calls, ","), "open /v1,remove /d1", "the clicks")

-- a volume that is not mounted and has no size
drive.volumes = {{path = "/v1", name = "X"}}
eq(texts(view.menu(drive, actions)), "SanDisk Flash | X | Open | Eject", "no value")

-- several volumes: a line to open for each
drive.volumes = {
    {path = "/v1", name = "alpha", size_text = "8 GB", mount = "/media/a"},
    {path = "/v2", name = "beta", size_text = "4 GB"},
}
items = view.menu(drive, actions)
eq(texts(items), "SanDisk Flash | Open alpha · 8 GB · Mounted | Open beta · 4 GB | Eject", "two volumes")
items[3].on_click()
eq(calls[#calls], "open /v2", "the second volume")

-- a drive that can't be switched off is unmounted while it is mounted, else
-- there is nothing to do with it
drive.can_remove = false
eq(items[#items].text, "Eject", "the items are not changed after")
eq(texts(view.menu(drive, actions)):match("[^|]*$"), " Unmount", "unmount")
drive.mounted = false
eq(texts(view.menu(drive, actions)):find("Unmount"), nil, "nothing to unmount")
eq(texts(view.menu(drive, actions)):find("Eject"), nil, "nor to eject")

-- a name that is too long
drive.name = string.rep("é", 60)
eq(view.menu(drive, actions)[1].text, string.rep("é", 40) .. "…", "a long name is shortened")

-- the icon of a drive
drive.name, drive.mounted = "Stick", true
local look = view.look(drive, actions)
eq(look.icon, "drive-removable-media", "the icon")
eq(look.title, "Stick", "the title")
eq(look.marked, true, "a mounted drive is marked")
drive.mounted = false
eq(view.look(drive, actions).marked, false, "not mounted")

-- nothing to show, and no service
eq(view.present({drives = {drive}}), true, "there is something")
eq(view.present({drives = {}}), false, "no drives")
eq(view.present(nil), false, "no state")
)LUA"));
}

namespace {

//! The whole plugin on a bus without a daemon that plays UDisks
class MediaBusTest : public MediaTest {
  protected:
    void SetUp() override
    {
        MediaTest::SetUp();
        services.connect_bus = [this](BusType,
                                      std::string&) -> std::unique_ptr<Bus> {
            ++connects;
            return daemon.connect(loop.timers);
        };
        services.show_osd = [this](const tiny::wm::OsdContent& content,
                                   std::chrono::milliseconds) {
            shown.push_back(content.text);
        };
        daemon.set_owner("org.freedesktop.UDisks2", ":1.9");
        daemon.on("GetManagedObjects", [this](const Message& call) {
            ++reads;
            if (!error.empty()) {
                return std::optional<Message>(
                        Message::error_to(call, error, "text"));
            }
            return std::optional<Message>(Message::reply_to(call, {managed()}));
        });
        root = tree.path / "tools";
        fs::create_directories(root);
        calls = (root / "calls").string();
        const fs::path program = root / "xdg-open";
        std::ofstream(program) << "#!/bin/sh\necho \"$*\" >> " << calls << "\n";
        fs::permissions(program, fs::perms::owner_all);
        path = std::make_unique<EnvVar>(
                "PATH", root.string() + ":" + std::string(getenv("PATH")));
    }

    void TearDown() override
    {
        host.reset();
        path.reset();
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

    //! The whole plugin, as the shell runs it; `extra` is Lua that is added to
    //! the end of it (it sees the state of the plugin, as a click would)
    void start_plugin(const std::string& extra = "")
    {
        tree.add("media", "tiny.log('replaced below')");
        copy_plugin(tree.path / "media", false);
        if (!extra.empty()) {
            std::ofstream(tree.path / "media" / "plugin.lua", std::ios::app)
                    << "\n"
                    << extra;
        }
        before = icons();
        host = std::make_unique<PluginHost>(services);
        host->apply(tree.find(), config);
        EXPECT_EQ(host->error_of("media"), "");
        settle();
    }

    //! The icons of the plugin in the dock: one for every drive
    size_t icons() { return dock.extra_count(); }

    //! An interface of an object that UDisks keeps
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
        for (const auto& [object, interfaces] : objects) {
            all.emplace_back(object, Value::dictionary(interfaces));
        }
        return Value::dictionary(std::move(all));
    }

    //! A drive; USB disks are switched off, the others are ejected
    void add_drive(const std::string& name, bool power_off = true,
                   bool eject = false)
    {
        objects[std::string(ROOT) + "drives/" + name] = {
                iface(DRIVE, {{"Vendor", Value::string("SanDisk")},
                              {"Model", Value::string(name)},
                              {"Size", Value::uint64(16000000000)},
                              {"CanPowerOff", Value::boolean(power_off)},
                              {"Ejectable", Value::boolean(eject)}})};
    }

    //! A volume of a drive; `mount` is where it is mounted, "" when it is not
    void add_volume(const std::string& drive, const std::string& block,
                    const std::string& label, const std::string& mount = "")
    {
        std::vector<Value> points;
        if (!mount.empty()) {
            points.push_back(Value::bytes(mount + std::string(1, '\0')));
        }
        objects[std::string(ROOT) + "block_devices/" + block] = {
                iface(BLOCK, {{"Drive", Value::object_path(std::string(ROOT) +
                                                           "drives/" + drive)},
                              {"IdLabel", Value::string(label)},
                              {"IdType", Value::string("vfat")},
                              {"Size", Value::uint64(8000000000)},
                              {"HintSystem", Value::boolean(false)},
                              {"HintIgnore", Value::boolean(false)}}),
                iface(FILESYSTEM, {{"MountPoints",
                                    Value::array("ay", std::move(points))}})};
    }

    //! One stick with one volume
    void add_stick(const std::string& mount = "")
    {
        add_drive("Flash");
        add_volume("Flash", "sdb1", "STICK", mount);
    }

    void changed(const std::string& interface, const std::string& key,
                 const std::string& sender = ":1.9")
    {
        daemon.signal(sender, std::string(ROOT) + "block_devices/sdb1",
                      "org.freedesktop.DBus.Properties", "PropertiesChanged",
                      {Value::string(interface),
                       Value::dictionary({{key, variant_of(Value::real(1))}}),
                       Value::strings({})});
        settle(400ms);
    }

    //! What xdg-open was given, one call a line; waits a moment for it
    std::string opened(size_t count = 1)
    {
        loop.run_until(
                [&] {
                    daemon.pump();
                    return slurp(calls).size() >= count;
                },
                2s);
        return slurp(calls);
    }

    static std::string slurp(const std::string& file)
    {
        std::ifstream in(file);
        return {std::istreambuf_iterator<char>(in),
                std::istreambuf_iterator<char>()};
    }

    FakeDaemon daemon;
    std::map<std::string, std::vector<std::pair<std::string, Value>>> objects;
    std::string error;
    std::vector<std::string> shown;
    std::string calls;
    fs::path root;
    std::unique_ptr<EnvVar> path;
    int connects = 0;
    int reads = 0;
    size_t before = 0;
    std::unique_ptr<PluginHost> host; //!< first to go: it uses the bus
};

} // namespace

TEST_F(MediaBusTest, an_icon_is_in_the_dock_only_while_a_drive_is_plugged_in)
{
    start_plugin();
    EXPECT_EQ(connects, 1);
    EXPECT_EQ(reads, 1);
    EXPECT_EQ(icons(), before); // nothing plugged in: no icon

    add_stick();
    daemon.signal(":1.9", "/org/freedesktop/UDisks2",
                  "org.freedesktop.DBus.ObjectManager", "InterfacesAdded", {});
    settle(400ms);
    EXPECT_EQ(reads, 2);
    EXPECT_EQ(icons(), before + 1);

    objects.clear();
    daemon.signal(":1.9", "/org/freedesktop/UDisks2",
                  "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved",
                  {});
    settle(400ms);
    EXPECT_EQ(icons(), before); // the stick is out: the icon goes
    host->stop();
}

TEST_F(MediaBusTest, a_stick_that_is_there_at_the_start_has_its_icon)
{
    add_stick();
    start_plugin();
    EXPECT_EQ(icons(), before + 1);
    host->stop();
}

TEST_F(MediaBusTest,
       a_volume_that_is_not_mounted_is_mounted_and_its_folder_opened)
{
    add_stick();
    daemon.on("Mount", [](const Message& call) {
        return std::optional<Message>(
                Message::reply_to(call, {Value::string("/run/media/u/STICK")}));
    });
    start_plugin("tiny.after(100, function() "
                 "actions.open(state.drives[1].volumes[1]) end)");
    ASSERT_TRUE(loop.run_until(
            [&] {
                daemon.pump();
                return !daemon.sent_of("Mount").empty();
            },
            2s));
    const Message mount = daemon.sent_of("Mount")[0];
    EXPECT_EQ(mount.path, "/org/freedesktop/UDisks2/block_devices/sdb1");
    EXPECT_EQ(mount.interface, "org.freedesktop.UDisks2.Filesystem");
    ASSERT_EQ(mount.args.size(), 1u);
    EXPECT_EQ(mount.args[0].signature(), "a{sv}");
    // the folder is opened by the program that the system chooses for folders
    EXPECT_EQ(opened(), "/run/media/u/STICK\n");
    host->stop();
}

TEST_F(MediaBusTest, a_volume_that_is_mounted_is_only_opened)
{
    add_stick("/run/media/u/STICK");
    start_plugin("tiny.after(100, function() "
                 "actions.open(state.drives[1].volumes[1]) end)");
    EXPECT_EQ(opened(), "/run/media/u/STICK\n");
    EXPECT_TRUE(daemon.sent_of("Mount").empty());
    host->stop();
}

TEST_F(MediaBusTest, a_mount_that_fails_says_why_and_opens_nothing)
{
    add_stick();
    daemon.fail("Mount", "org.freedesktop.UDisks2.Error.DeviceBusy");
    start_plugin(R"LUA(
tiny.after(100, function() actions.open(state.drives[1].volumes[1]) end)
tiny.after(600, function() tiny.log("BUSY " .. tostring(busy)) end)
)LUA");
    settle(800ms);
    EXPECT_EQ(shown,
              (std::vector<std::string>{"A program uses it: close its files "
                                        "first"}));
    EXPECT_TRUE(logged("BUSY false"));
    EXPECT_EQ(slurp(calls), "");
    host->stop();
}

TEST_F(MediaBusTest, a_volume_that_is_mounted_already_is_opened)
{
    // another program mounted it just before the click: UDisks says so
    add_stick();
    daemon.on("Mount", [this](const Message& call) {
        add_stick("/run/media/u/STICK");
        return std::optional<Message>(Message::error_to(
                call, "org.freedesktop.UDisks2.Error.AlreadyMounted", "at"));
    });
    start_plugin("tiny.after(100, function() "
                 "actions.open(state.drives[1].volumes[1]) end)");
    EXPECT_EQ(opened(), "/run/media/u/STICK\n");
    settle(800ms);
    EXPECT_TRUE(shown.empty()); // nothing went wrong
    host->stop();
}

TEST_F(MediaBusTest, a_click_while_a_change_runs_starts_nothing_else)
{
    add_stick();
    daemon.ignore("Mount"); // UDisks answers later
    start_plugin(R"LUA(
tiny.after(100, function()
    local volume = state.drives[1].volumes[1]
    actions.open(volume)
    actions.open(volume)
    actions.remove(state.drives[1])
end)
)LUA");
    settle(500ms);
    EXPECT_EQ(daemon.sent_of("Mount").size(), 1u);
    EXPECT_TRUE(daemon.sent_of("PowerOff").empty());
    host->stop();
}

TEST_F(MediaBusTest, a_drive_is_removed_by_unmounting_and_switching_it_off)
{
    add_drive("Flash");
    add_volume("Flash", "sdb1", "ONE", "/run/media/u/ONE");
    add_volume("Flash", "sdb2", "TWO", "/run/media/u/TWO");
    add_volume("Flash", "sdb3", "THREE");
    daemon.answer("Unmount", {});
    daemon.answer("PowerOff", {});
    start_plugin(
            "tiny.after(100, function() actions.remove(state.drives[1]) end)");
    ASSERT_TRUE(loop.run_until(
            [&] {
                daemon.pump();
                return !daemon.sent_of("PowerOff").empty();
            },
            2s));
    // what is mounted is unmounted, one after another, and what is not is left
    const auto unmounts = daemon.sent_of("Unmount");
    ASSERT_EQ(unmounts.size(), 2u);
    EXPECT_EQ(unmounts[0].path, "/org/freedesktop/UDisks2/block_devices/sdb1");
    EXPECT_EQ(unmounts[1].path, "/org/freedesktop/UDisks2/block_devices/sdb2");
    const Message off = daemon.sent_of("PowerOff")[0];
    EXPECT_EQ(off.path, "/org/freedesktop/UDisks2/drives/Flash");
    EXPECT_EQ(off.interface, "org.freedesktop.UDisks2.Drive");
    settle(300ms);
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_EQ(shown[0], "SanDisk Flash can be removed");
    EXPECT_TRUE(daemon.sent_of("Eject").empty());
    host->stop();
}

TEST_F(MediaBusTest, a_drive_that_is_not_powered_off_is_ejected)
{
    add_drive("Flash", false, true);
    add_volume("Flash", "sdb1", "ONE");
    daemon.answer("Eject", {});
    start_plugin(
            "tiny.after(100, function() actions.remove(state.drives[1]) end)");
    ASSERT_TRUE(loop.run_until(
            [&] {
                daemon.pump();
                return !daemon.sent_of("Eject").empty();
            },
            2s));
    EXPECT_TRUE(daemon.sent_of("Unmount").empty()); // it was not mounted
    EXPECT_TRUE(daemon.sent_of("PowerOff").empty());
    host->stop();
}

TEST_F(MediaBusTest, a_drive_that_can_neither_is_unmounted_only)
{
    add_drive("Flash", false, false);
    add_volume("Flash", "sdb1", "ONE", "/run/media/u/ONE");
    daemon.answer("Unmount", {});
    start_plugin(
            "tiny.after(100, function() actions.remove(state.drives[1]) end)");
    settle(500ms);
    EXPECT_EQ(daemon.sent_of("Unmount").size(), 1u);
    EXPECT_TRUE(daemon.sent_of("PowerOff").empty());
    EXPECT_TRUE(daemon.sent_of("Eject").empty());
    EXPECT_EQ(shown.size(), 1u); // it can be taken out now
    host->stop();
}

TEST_F(MediaBusTest, a_volume_that_is_busy_stops_the_removal)
{
    add_drive("Flash");
    add_volume("Flash", "sdb1", "ONE", "/run/media/u/ONE");
    add_volume("Flash", "sdb2", "TWO", "/run/media/u/TWO");
    daemon.fail("Unmount", "org.freedesktop.UDisks2.Error.DeviceBusy");
    start_plugin(
            "tiny.after(100, function() actions.remove(state.drives[1]) end)");
    settle(800ms);
    EXPECT_EQ(daemon.sent_of("Unmount").size(),
              1u); // the next one is not tried
    EXPECT_TRUE(daemon.sent_of("PowerOff").empty());
    // it can't be taken out, and the user is told why
    EXPECT_EQ(shown,
              (std::vector<std::string>{"A program uses it: close its files "
                                        "first"}));
    host->stop();
}

TEST_F(MediaBusTest, a_volume_that_is_not_mounted_any_more_is_no_failure)
{
    add_drive("Flash");
    add_volume("Flash", "sdb1", "ONE", "/run/media/u/ONE");
    daemon.fail("Unmount", "org.freedesktop.UDisks2.Error.NotMounted");
    daemon.answer("PowerOff", {});
    start_plugin(
            "tiny.after(100, function() actions.remove(state.drives[1]) end)");
    settle(500ms);
    EXPECT_EQ(daemon.sent_of("PowerOff").size(), 1u);
    host->stop();
}

TEST_F(MediaBusTest, a_computer_without_a_bus_shows_nothing)
{
    services.connect_bus = [this](BusType,
                                  std::string& reason) -> std::unique_ptr<Bus> {
        ++connects;
        reason = "no bus here";
        return nullptr;
    };
    start_plugin("for i = 1, 5 do tiny.after(50 * i, look) end");
    settle(400ms);
    EXPECT_EQ(connects, 1); // not asked at every look
    EXPECT_EQ(icons(), before);
    EXPECT_TRUE(logged("no D-Bus: no bus here"));
    host->stop();
}

TEST_F(MediaBusTest, a_computer_without_udisks_is_not_asked_at_every_look)
{
    error = "org.freedesktop.DBus.Error.ServiceUnknown";
    start_plugin("for i = 1, 5 do tiny.after(50 * i, look) end");
    settle(500ms);
    EXPECT_EQ(reads, 1);
    EXPECT_EQ(icons(), before);
    EXPECT_TRUE(logged("The disk service (udisksd) is not installed"));
    // it is asked again when the service comes
    error.clear();
    add_stick();
    daemon.set_owner("org.freedesktop.UDisks2", ":1.10");
    settle(500ms);
    EXPECT_EQ(reads, 2);
    EXPECT_EQ(icons(), before + 1);
    host->stop();
}

TEST_F(MediaBusTest,
       a_lost_bus_takes_the_icon_away_and_the_next_look_asks_again)
{
    add_stick();
    start_plugin("tiny.after(900, look)");
    EXPECT_EQ(icons(), before + 1);
    error = "org.freedesktop.DBus.Error.Disconnected";
    changed("org.freedesktop.UDisks2.Filesystem", "MountPoints");
    EXPECT_EQ(icons(), before);
    EXPECT_TRUE(logged("The connection to the system bus is lost"));
    error.clear(); // the bus is back
    settle(800ms);
    EXPECT_EQ(icons(), before + 1);
    host->stop();
}

TEST_F(MediaBusTest, a_look_that_fails_does_not_take_the_icon_away)
{
    add_stick();
    start_plugin("tiny.after(900, look)");
    EXPECT_EQ(icons(), before + 1);
    // the service is slow: the answer does not come in time
    error = "org.freedesktop.DBus.Error.NoReply";
    changed("org.freedesktop.UDisks2.Filesystem", "MountPoints");
    EXPECT_EQ(reads, 2);
    EXPECT_EQ(icons(), before + 1);
    EXPECT_TRUE(logged("The disk service (udisksd) does not answer"));
    // and the next look is not put off: it finds the stick gone
    error.clear();
    objects.clear();
    settle(800ms);
    EXPECT_EQ(reads, 3);
    EXPECT_EQ(icons(), before);
    host->stop();
}

TEST_F(MediaBusTest, a_reason_is_written_to_the_log_once)
{
    error = "org.freedesktop.DBus.Error.NoReply";
    start_plugin("for i = 1, 4 do tiny.after(100 * i, look) end");
    settle(800ms);
    EXPECT_GE(reads, 3);
    int told = 0;
    for (const std::string& line : lines) {
        told += line.find("does not answer") != std::string::npos ? 1 : 0;
    }
    EXPECT_EQ(told, 1);
    host->stop();
}

TEST_F(MediaBusTest, a_drive_is_not_removed_with_a_volume_that_is_not_shown)
{
    // nine volumes are more than the window shows; the last one is mounted
    add_drive("Flash");
    for (int i = 1; i <= 9; ++i) {
        add_volume("Flash", "sdb" + std::to_string(i),
                   "vol" + std::to_string(i),
                   i == 9 ? "/run/media/u/vol9" : "");
    }
    daemon.answer("Unmount", {});
    daemon.answer("PowerOff", {});
    start_plugin(R"LUA(
tiny.after(100, function()
    tiny.log("VOLUMES " .. #state.drives[1].volumes)
    actions.remove(state.drives[1])
end)
)LUA");
    ASSERT_TRUE(loop.run_until(
            [&] {
                daemon.pump();
                return !daemon.sent_of("PowerOff").empty();
            },
            2s));
    EXPECT_TRUE(logged("VOLUMES 8"));
    const auto unmounts = daemon.sent_of("Unmount");
    ASSERT_EQ(unmounts.size(), 1u);
    EXPECT_EQ(unmounts[0].path, "/org/freedesktop/UDisks2/block_devices/sdb9");
    host->stop();
}

TEST_F(MediaBusTest, only_what_is_shown_makes_a_new_look)
{
    add_stick();
    start_plugin();
    EXPECT_EQ(reads, 1);
    changed("org.freedesktop.UDisks2.Filesystem", "Size"); // not shown
    changed("org.freedesktop.UDisks2.Block", "Configuration");
    changed("org.freedesktop.UDisks2.Filesystem", "MountPoints",
            ":1.55"); // another program
    EXPECT_EQ(reads, 1);
    changed("org.freedesktop.UDisks2.Filesystem", "MountPoints");
    EXPECT_EQ(reads, 2);
    changed("org.freedesktop.UDisks2.Block", "IdLabel");
    EXPECT_EQ(reads, 3);
    host->stop();
}

TEST_F(MediaBusTest, a_burst_of_changes_is_one_look)
{
    add_stick();
    start_plugin();
    for (int i = 0; i < 5; ++i) {
        daemon.signal(":1.9", std::string(ROOT) + "block_devices/sdb1",
                      "org.freedesktop.DBus.Properties", "PropertiesChanged",
                      {Value::string("org.freedesktop.UDisks2.Filesystem"),
                       Value::dictionary(
                               {{"MountPoints", variant_of(Value::real(1))}}),
                       Value::strings({})});
    }
    settle(500ms);
    EXPECT_EQ(reads, 2);
    host->stop();
}

TEST_F(MediaBusTest, a_click_on_the_icon_mounts_the_drive_and_opens_its_folder)
{
    add_stick();
    daemon.on("Mount", [](const Message& call) {
        return std::optional<Message>(
                Message::reply_to(call, {Value::string("/run/media/u/STICK")}));
    });
    start_plugin();
    ASSERT_EQ(icons(), 1u);

    click_dock_icon(0);

    ASSERT_TRUE(loop.run_until(
            [&] {
                daemon.pump();
                return !daemon.sent_of("Mount").empty();
            },
            2s));
    EXPECT_EQ(opened(), "/run/media/u/STICK\n");
    host->stop();
}

TEST_F(MediaBusTest, a_click_on_a_mounted_drive_only_opens_its_folder)
{
    add_stick("/run/media/u/STICK");
    start_plugin();

    click_dock_icon(0);

    EXPECT_EQ(opened(), "/run/media/u/STICK\n");
    EXPECT_TRUE(daemon.sent_of("Mount").empty());
    host->stop();
}

TEST_F(MediaBusTest, every_drive_has_its_own_icon_with_its_own_menu)
{
    add_drive("Alpha");
    add_volume("Alpha", "sdb1", "ONE");
    add_drive("Beta");
    add_volume("Beta", "sdc1", "TWO", "/run/media/u/TWO");
    start_plugin();
    ASSERT_EQ(icons(), 2u);

    click_dock_icon(1, Button3);

    // the drives are sorted by name
    EXPECT_EQ(dock_menu(),
              (std::vector<std::string>{"SanDisk Beta", "TWO · 8 GB · Mounted",
                                        "Open", "Eject"}));
    dock.get_menu().unmap();
    click_dock_icon(0, Button3);
    EXPECT_EQ(dock_menu(),
              (std::vector<std::string>{"SanDisk Alpha", "ONE · 8 GB", "Open",
                                        "Eject"}));
    host->stop();
}

TEST_F(MediaBusTest, open_in_the_menu_mounts_the_volume_and_opens_it)
{
    add_stick();
    daemon.on("Mount", [](const Message& call) {
        return std::optional<Message>(
                Message::reply_to(call, {Value::string("/run/media/u/STICK")}));
    });
    start_plugin();

    click_dock_icon(0, Button3);
    choose_in_dock(2);

    EXPECT_EQ(opened(), "/run/media/u/STICK\n");
    host->stop();
}

TEST_F(MediaBusTest, eject_in_the_menu_removes_the_drive_safely)
{
    add_stick("/run/media/u/STICK");
    daemon.answer("Unmount", {});
    daemon.answer("PowerOff", {});
    start_plugin();

    click_dock_icon(0, Button3);
    choose_in_dock(3);

    ASSERT_TRUE(loop.run_until(
            [&] {
                daemon.pump();
                return !daemon.sent_of("PowerOff").empty();
            },
            2s));
    EXPECT_EQ(daemon.sent_of("Unmount").size(), 1u);
    settle(300ms);
    EXPECT_EQ(shown,
              (std::vector<std::string>{"SanDisk Flash can be removed"}));
    host->stop();
}

TEST_F(MediaBusTest, the_name_and_the_volume_in_the_menu_do_nothing)
{
    add_stick();
    start_plugin();

    click_dock_icon(0, Button3);
    choose_in_dock(0);
    click_dock_icon(0, Button3);
    choose_in_dock(1);

    settle(300ms);
    EXPECT_TRUE(daemon.sent_of("Mount").empty());
    EXPECT_EQ(slurp(calls), "");
    host->stop();
}

TEST_F(MediaBusTest, the_icons_go_with_the_plugin)
{
    add_stick();
    start_plugin();
    ASSERT_EQ(icons(), 1u);

    host->stop();

    EXPECT_EQ(icons(), 0u);
}

#endif // TINY_HAVE_LUA
