#pragma once

#include <X11/Xlib.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "dbus/bus.h"
#include "demo/dialog.h"
#include "demo/inhibit.h"
#include "demo/loop.h"
#include "demo/main_window.h"
#include "demo/notifications.h"
#include "demo/registry.h"
#include "demo/session_bus.h"
#include "demo/tray.h"
#include "fd_watch.h"
#include "timers.h"

namespace tiny::demo {

//! Makes the connection to the session bus, served by the event loop of the
//! program; null with the reason in `error`
using BusConnect = std::function<std::unique_ptr<tiny::dbus::Bus>(
        tiny::Timers& timers, tiny::FdWatch& watches, std::string& error)>;

/**
 * @short What lives as long as the program: the loop, the features and their
 * commands.
 *
 * Without a display the commands can be listed and looked up only. Without
 * `connect` the session bus is the one of the environment.
 */
class Features {
  public:
    explicit Features(::Display* display, const BusConnect& connect = {});

    Features(const Features&) = delete;
    Features& operator=(const Features&) = delete;

    //! The rows of the main window
    std::vector<Row> rows();

    //! Run a command for a control of the window: `print` gets the same line
    //! of the reply as a script gives, then `done` the result
    void click(const std::string& command,
               const std::function<void(const std::string&)>& print,
               const Done& done) const;

    // in this order: what uses another is destroyed before it
    Loop loop;
    SessionBus session;
    Emit on_event; //!< where the events of the features go
    Notifications notifications;
    Inhibit inhibit;
    Dialogs dialogs;
    Tray tray;
    std::function<void()> repaint; //!< the colors of the theme in the windows
    Registry registry;

  private:
    //! The events of the features go to whatever listens at the time
    Emit emitter();
    //! Makes connections to the session bus
    SessionBus::Connect connector(const BusConnect& connect);
};

} // namespace tiny::demo
