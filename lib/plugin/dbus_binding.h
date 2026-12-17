#pragma once

#include <functional>
#include <memory>
#include <string>

#include "dbus/connect.h"
#include "timers.h"

struct lua_State;

namespace tiny::plugin {

/**
 * @short `tiny.dbus` of one plugin: the calls, signals and objects of a bus.
 *
 * A plugin asks for a bus with `tiny.dbus.system()` or `tiny.dbus.session()`
 * and gets an object that calls methods and reads properties
 * (`call`, `get_property`), follows signals (`subscribe`) and answers the
 * calls of others (`export`). Nothing blocks: the function of a plugin is
 * called later from the loop of the shell. The calls, subscriptions and
 * objects of a plugin end with the plugin, and when the bus is lost. A build
 * without D-Bus, or a computer without a bus, gives no bus (`nil` and the
 * reason). The interface is described in doc/developers/plugins.md.
 */
class DbusBinding {
  public:
    struct Services {
        //! The connection to the bus of the type, shared by the plugins; null
        //! with the reason in `error` when there is none
        std::function<std::shared_ptr<dbus::Bus>(dbus::BusType,
                                                 std::string& error)>
                bus;
        tiny::Timers* timers = nullptr;
        //! A connection that the plugin does not use any more. It may be in
        //! the middle of calling a function of the plugin, so the owner lets
        //! it go later, from the loop.
        std::function<void(std::shared_ptr<dbus::Bus>)> retire;
        //! Call the function that is in the registry under `ref` with the
        //! `nargs` values on top of the stack of the plugin; false when it
        //! failed (the error is logged by the one who calls)
        std::function<bool(int ref, int nargs)> call;
    };

    //! Makes the table `tiny.dbus` in the global `tiny` of the state `L`
    DbusBinding(lua_State* L, Services services);

    //! Ends everything that the plugin started; `L` must be alive
    ~DbusBinding();

    DbusBinding(const DbusBinding&) = delete;
    DbusBinding& operator=(const DbusBinding&) = delete;

    struct Impl;

  private:
    std::unique_ptr<Impl> impl;
};

} // namespace tiny::plugin
