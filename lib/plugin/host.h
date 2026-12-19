#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "dbus/connect.h"
#include "fd_watch.h"
#include "plugin/plugin_info.h"
#include "timers.h"
#include "wm/config.h"
#include "wm/dock.h"
#include "wm/osd.h"
#include "wm/panel.h"

namespace tiny::plugin {

//! What the plugins get from the shell
struct HostServices {
    wm::Panel* panel = nullptr; //!< where the widgets go; must be realized
    //! Where `tiny.dock.button` puts its icons; null: there is no dock and
    //! the call is an error
    wm::Dock* dock = nullptr;
    Timers* timers = nullptr;
    FdWatch* watches = nullptr;
    //! The symbolic icons for the widgets; null: the widgets have no icons
    wm::SymbolicIcons* icons = nullptr;
    //! The style of the theme in use: "dark" or "light"
    std::function<std::string()> theme;
    //! How the style is chosen: "auto" while it follows the time of day, else
    //! the style ("dark" or "light"); `tiny.theme_mode()`. Null: the style
    //! is chosen by hand.
    std::function<std::string()> theme_mode;
    //! Change the theme to "dark" or "light", or to "auto" (follow the time
    //! of day, `tiny.set_theme`). Null: the shell has no way to do it and
    //! `tiny.set_theme` does nothing.
    std::function<void(const std::string&)> set_theme;
    //! The on-screen display of `tiny.osd`: show it, and take it away (when
    //! the plugins stop). Null: there is none and `tiny.osd` does nothing.
    std::function<void(const wm::OsdContent&, std::chrono::milliseconds)>
            show_osd;
    std::function<void()> hide_osd;
    //! `tiny.can_sleep` and `tiny.sleep` ("suspend" or "hibernate"): whether
    //! the computer can do it, and do it (the screen is locked first). Null:
    //! the computer can't and `tiny.sleep` returns false.
    std::function<bool(const std::string& action)> can_sleep;
    std::function<bool(const std::string& action)> sleep;
    //! Take a special key of the keyboard for `tiny.on_key`: `pressed` is
    //! called when it is pressed. The id for `release_key`, or 0 and `error`
    //! when the key can't be taken (another program has it). Null: the
    //! plugins can't take keys.
    std::function<int(KeySym keysym, std::function<void(bool repeat)> pressed,
                      std::string& error)>
            grab_key;
    std::function<void(int id)> release_key;
    //! The connection to a bus for `tiny.dbus`, the first time a plugin asks
    //! for it (the plugins share it). Null: `dbus::connect()` with the loop of
    //! the shell; the tests give a bus without a daemon. Null from it, with the
    //! reason in `error`: there is no bus.
    std::function<std::unique_ptr<dbus::Bus>(dbus::BusType, std::string& error)>
            connect_bus;
    //! A line for the log; empty for the standard error
    std::function<void(const std::string&)> log;
    std::string version; //!< `tiny.version`
};

/**
 * @short Runs the Lua plugins.
 *
 * Every plugin has its own Lua state, so a plugin cannot reach another one,
 * and an error stops only the plugin that made it. The code runs in the loop
 * of the shell and must not block it: a program is started with `tiny.exec`
 * and the result is called later, a function that runs for more than two
 * seconds is stopped.
 *
 * Without Lua (`LUA=no`, or no Lua found by the build) `available()` is false
 * and `apply()` runs nothing. Most of the plugins' interface is described in
 * doc/developers/plugins.md.
 */
class PluginHost {
  public:
    explicit PluginHost(HostServices services);

    ~PluginHost();

    PluginHost(const PluginHost&) = delete;
    PluginHost& operator=(const PluginHost&) = delete;

    //! Whether this build can run plugins. A constant, so a build without Lua
    //! leaves out what only the plugins need.
    static constexpr bool available()
    {
#ifdef TINY_HAVE_LUA
        return true;
#else
        return false;
#endif
    }

    /**
     * @short Make the running plugins what the configuration wants.
     *
     * A plugin runs when `plugin_enabled()` says so. When the set of the
     * running plugins or their order (`[panel] order`) changes, or the
     * settings of one that can't follow them live (it did not call
     * `tiny.on_config`), all of them are stopped and started again; otherwise
     * the plugins that asked for it are told that the configuration changed.
     * A plugin that fails to start is logged and left stopped.
     *
     * Returns true when the plugins were started again.
     */
    bool apply(const std::vector<PluginInfo>& found, const wm::Config& config);

    //! Stop all the plugins; their widgets are removed from the panel
    void stop();

    //! The ids of the plugins that run, in the order they started
    std::vector<std::string> running() const;

    //! What went wrong in the plugin that did not start, empty when nothing
    std::string error_of(const std::string& id) const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace tiny::plugin
