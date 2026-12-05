#pragma once

#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "demo/dbus_menu.h"
#include "demo/registry.h"
#include "demo/session_bus.h"
#include "demo/tray_menu.h"
#include "timers.h"

namespace tiny::demo {

/**
 * @short A status icon of the StatusNotifierItem Specification with a menu of
 * `com.canonical.dbusmenu`.
 *
 * The specification names its interfaces `org.freedesktop`, the hosts that
 * exist use `org.kde`: the watcher of `org.kde` is asked first. The item has
 * a connection of its own, which is closed with it: not every host lets an
 * item go when only its name is released. The watcher is asked on the bus of
 * the program. Events:
 * `tray.activated`, `tray.menu` and, when the icon goes without a command,
 * `tray.removed`, all with `kind` "sni".
 */
class StatusItem {
  public:
    static constexpr const char* object = "/StatusNotifierItem";
    static constexpr const char* menu_object = "/MenuBar";

    //! The bus and the timers must live longer; `connect` makes the
    //! connection of the item
    StatusItem(SessionBus& bus, SessionBus::Connect connect,
               tiny::Timers& timers, Emit emit);
    ~StatusItem();

    StatusItem(const StatusItem&) = delete;
    StatusItem& operator=(const StatusItem&) = delete;

    void add(const Done& done);
    void remove(const Done& done);

    bool active() const { return shown; }

    //! How often the watcher is asked for the list, and how long it waits
    static constexpr int attempts = 10;
    static constexpr std::chrono::milliseconds pause{200};

  private:
    tiny::dbus::Bus* attach(const Done& done);
    //! Look for the watcher of one of the two names
    void probe(size_t which, const Done& done);
    void claim(bool host, const Done& done);
    void enroll(bool host, const Done& done);
    //! Gets nothing when it is as wanted, else what is wrong
    using Waited = std::function<void(const std::optional<Result>& wrong)>;
    //! Wait until the watcher lists the item `item`, or does not any more
    //! (`wanted`); it is asked `left` times
    void await_list(const std::string& item, const std::string& unique,
                    bool wanted, int left, const Waited& then);
    //! Give up the icon that could not be added, and end the command
    void give_up(const Done& done, const Result& result);
    //! Close the connection of the item, with its name and objects
    void withdraw();
    //! The icon goes without a command: `by` says what took it. While it is
    //! added, the command tells that instead of an event.
    void lose(const std::string& by);
    void on_owner(const std::string& now);
    tiny::dbus::Message answer(const tiny::dbus::Message& call);
    void chosen(int id);
    Json about() const;

    //! The connection of the item, and its calls, which go first
    struct Link {
        std::unique_ptr<tiny::dbus::Bus> bus;
        std::unique_ptr<tiny::dbus::Scope> calls;
    };

    SessionBus& session;
    SessionBus::Connect connect;
    tiny::Timers& timers;
    Emit emit;
    TrayMenu menu;
    DbusMenu dbus_menu;
    std::unique_ptr<tiny::dbus::Scope> calls;
    std::unique_ptr<Link> link; //!< null while there is no item
    //! The connections to be closed: later, the function that gives one up
    //! may be its own
    std::vector<std::unique_ptr<Link>> retired;
    tiny::Timers::Id cleanup = 0;
    unsigned made = 0;  //!< items so far, each has a name of its own
    std::string lost;   //!< what took the icon while it was added
    size_t watcher = 0; //!< of the two names
    std::string owner;  //!< of the watcher
    std::string name;   //!< of the item, "" while it has none
    bool shown = false;
    bool busy = false; //!< a command waits
};

} // namespace tiny::demo
