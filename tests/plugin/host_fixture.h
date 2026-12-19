#pragma once

// What the tests of the plugins share: the loop of the shell without a
// display, a directory of plugins, and a fixture with a panel and the services
// of the host.

#include "wm_helpers.h"

#include <poll.h>
#include <sys/stat.h>

#include <algorithm>
#include <chrono>
#include <functional>
#include <map>
#include <string>
#include <utility>

#include "plugin/host.h"
#include "plugin/plugin_info.h"

using namespace std::chrono_literals;
using namespace tiny::plugin;

// the header is only for the tests, every one of them has its own copy
// NOLINTNEXTLINE(cert-dcl59-cpp,misc-anonymous-namespace-in-header)
namespace {

//! The loop of the shell without the display: timers and watched descriptors
class Loop {
  public:
    tiny::Timers timers;
    tiny::FdWatch watches;

    template <class Done>
    bool run_until(Done done, std::chrono::milliseconds limit = 5s)
    {
        const auto end = tiny::Timers::Clock::now() + limit;
        while (!done() && tiny::Timers::Clock::now() < end) {
            std::vector<pollfd> fds;
            std::vector<tiny::FdWatch::Id> ids;
            watches.prepare(fds, ids);
            const int wait = std::min(timers.timeout_ms(), 20);
            poll(fds.data(), tiny::poll_count(fds), wait < 0 ? 20 : wait);
            timers.run_due();
            watches.dispatch(fds, ids, 0);
        }
        return done();
    }
};

//! A directory with the plugins, removed at the end
class PluginTree {
  public:
    PluginTree()
    {
        static int counter = 0;
        path = std::filesystem::temp_directory_path() /
               ("tiny-host-" + std::to_string(getpid()) + "-" +
                std::to_string(counter++));
        std::filesystem::remove_all(path);
        std::filesystem::create_directories(path);
    }
    ~PluginTree() { std::filesystem::remove_all(path); }
    PluginTree(const PluginTree&) = delete;
    PluginTree& operator=(const PluginTree&) = delete;

    void add(const std::string& id, const std::string& lua,
             const std::string& ini = "[plugin]\nenabled = yes\n",
             const std::string& file = "plugin.lua")
    {
        std::filesystem::create_directories(path / id);
        std::ofstream(path / id / "plugin.ini") << ini;
        std::ofstream(path / id / file) << lua;
    }

    std::vector<PluginInfo> find() const
    {
        PluginDirs dirs;
        dirs.user = path.string();
        return find_plugins(dirs);
    }

    std::filesystem::path path;
};

//! The keys of the shell, for `tiny.on_key`: what is grabbed, by the id
struct FakeKeys {
    std::map<int, std::pair<KeySym, std::function<void(bool)>>> grabbed;
    int grabs = 0;
    int next = 1;
    bool refuse = false;

    void attach(HostServices& services)
    {
        services.grab_key = [this](KeySym keysym, std::function<void(bool)> fn,
                                   std::string& error) {
            ++grabs;
            if (refuse) {
                error = "another program has the key";
                return 0;
            }
            grabbed[next] = {keysym, std::move(fn)};
            return next++;
        };
        services.release_key = [this](int id) { grabbed.erase(id); };
    }

    //! Press the key (`repeat`: it is held); false when nobody has it
    bool press(const char* name, bool repeat = false)
    {
        return press(XStringToKeysym(name), repeat);
    }

    bool press(KeySym keysym, bool repeat = false)
    {
        const auto found = std::find_if(grabbed.begin(), grabbed.end(),
                                        [keysym](const auto& item) {
                                            return item.second.first == keysym;
                                        });
        if (found == grabbed.end()) {
            return false;
        }
        const auto fn = found->second.second; // it may give the key back
        fn(repeat);
        return true;
    }
};

class HostTest : public ::testing::Test {
  protected:
    HostTest()
    {
        panel.realize(root_window(), 0, 0);
        dock.realize(root_window(), 0, 0);
        dock.set_events();
        dock.map_all();
        services.panel = &panel;
        services.dock = &dock;
        services.timers = &loop.timers;
        services.watches = &loop.watches;
        services.version = "9.8";
        services.theme = [this] { return theme; };
        services.log = [this](const std::string& line) {
            lines.push_back(line);
        };
    }

    //! Whether a line of the log has the text
    bool logged(const std::string& text) const
    {
        return std::any_of(lines.begin(), lines.end(),
                           [&](const std::string& line) {
                               return line.find(text) != std::string::npos;
                           });
    }

    size_t panel_children() { return children_of(panel.get_window()).size(); }

    //! The window of the icon of a plugin in the dock, from the left
    ::Window dock_icon(size_t index)
    {
        pump_events();
        std::vector<::Window> icons = mapped_children_of(dock.get_window());
        icons.erase(std::remove(icons.begin(), icons.end(),
                                dock.get_menu_button().get_window()),
                    icons.end());
        std::sort(icons.begin(), icons.end(), [](::Window a, ::Window b) {
            return attributes_of(a).x < attributes_of(b).x;
        });
        return index < icons.size() ? icons[index] : None;
    }

    //! A click of the left button, or of the right one
    void click_dock_icon(size_t index, unsigned int button = Button1)
    {
        const ::Window icon = dock_icon(index);
        ASSERT_NE(icon, None);
        XEvent release = make_event(ButtonRelease);
        release.xbutton.button = button;
        release.xbutton.y_root = 500;
        release.xbutton.y = 10;
        release.xbutton.x_root = 300;
        send(icon, make_event(EnterNotify));
        send(icon, release);
        pump_events();
    }

    //! The texts of the menu of the dock that is open now
    std::vector<std::string> dock_menu()
    {
        std::vector<std::string> texts;
        texts.reserve(dock.get_menu().count());
        for (size_t i = 0; i < dock.get_menu().count(); ++i) {
            texts.push_back(dock.get_menu().item(i).get_text());
        }
        return texts;
    }

    //! Choose an item of the open menu of the dock
    void choose_in_dock(size_t index)
    {
        send(dock.get_menu().item(index), EnterNotify);
        send(dock.get_menu().item(index), ButtonRelease);
        pump_events();
    }

    const WidgetFont font;
    const ShellFonts shell_fonts;
    tiny::wm::Panel panel;
    tiny::wm::Dock dock;
    Loop loop;
    HostServices services;
    std::string theme = "dark";
    std::vector<std::string> lines;
    PluginTree tree;
    tiny::wm::Config config;
};

} // namespace
