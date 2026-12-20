# Architecture



- **Layers.** The toolkit (`tiny::`) knows nothing about window management.
  The window management core (managing client windows, ICCCM, EWMH) does not
  depend on the panel, the dock or the launcher. The shell (panel, dock,
  menus, launcher) uses the core through a small interface, so that it can
  be replaced or moved to another process later.
- **One event loop.** All work runs in the single `poll()` based loop of the
  manager: X events, timers (clock) and child processes. Never block it:
  no sleeping, no waiting for a process, no slow file reading in a handler.
  A slow job (the directories of `PATH` for the run dialog) runs in a thread
  (`pthread_create`) that does not use X, and the loop asks later if the result
  is there; it must not wait for it. A program whose output is needed is run by
  `tiny::Runner`: the descriptor of its output is in the loop (`FdWatch`, next to
  `Timers`) and a function gets the result when the program ends or the time is
  up. This is how the plugins run programs.
- **Event handlers.** New code connects events with `std::function`
  (a lambda capturing `this`), registered and unregistered by RAII.
  Do not add new casts between unrelated pointer-to-member types.
- **No global state in new code.** The display, the themes (`tiny::theme`,
  `wm::shell_theme`) and the handler table are global today; new code takes what
  it needs as an argument (like `LauncherLayout::compute()` takes the theme),
  so that it can be tested and the globals can be removed later.
- **The end of a session is a state, not an exit.** The logout, the restart and
  the shutdown go through `Manager::end_session()`: the question, the
  `WM_DELETE_WINDOW` of every window and the wait for them are the phases of
  `SessionEnd` (without X, with the texts of the dialog) driven by one timer of
  the loop. Nothing sets `running = false` for a logout before the windows are
  closed (`SIGTERM` is the way to end at once).
- **Actions have names.** What a menu item, a key or a script can ask for is
  registered by name in the `ActionRegistry` of the manager ("logout",
  "run-dialog", "theme-toggle"); do not connect a new menu item to a private
  handler of the manager. A plugin gets a panel slot from `Panel::add_applet()`.
- **The panel places its widgets.** A widget has a group and a rank, not a
  position: `layout_panel()` (`lib/wm/panel_layout.*`, no X) says where each
  one is and which ones have no room. Hide a widget with
  `Panel::set_applet_shown()`, do not unmap it: the panel would not know.
- **Plugins are isolated and optional.** A plugin is Lua code with a Lua state of
  its own; the module `tiny` is the only way it reaches the shell
  (`lib/plugin/host.cc`), and every function of it either returns at once or
  calls back later from the loop. The directories of the plugins, the
  `plugin.ini` and the settings are read without Lua (`plugin_info.*`), so
  `tiny-settings` lists and sets plugins without linking Lua into its logic, and a
  shell built without Lua still knows what is installed. See
  [Writing plugins](plugins.md).
- **Two looks, same sizes.** The theme has the variants `Dark` (the default)
  and `Light`; a color belongs to `Style::colorize()`, never to a constructor
  or a widget, so that the variant can change while the shell runs
  (`Widget::restyle()`). The panel and the dock can have a `Look` of their
  own (`Auto` follows the theme): their widgets draw with
  `ShellTheme::panel_widgets` and `dock_widgets`, which a container gives to
  what it holds (`Widget::set_style_override()`); the title bars and the
  window buttons follow the variant of the theme.
- **Quiet by default.** A message for developers ("unhandled property") is
  written with `TINY_LOG()`, which prints only in a `make DEBUG=1` build. A
  problem the user can act on goes to `tiny::error()`.
- **Private messages only where no standard exists.** `tiny-settings` asks the
  shell to show the numbers of the monitors and to read `[monitors]` again
  with the client message `_TINY_SHELL_MONITORS`; `tiny-shell --reload` finds
  the shell through `_NET_SUPPORTING_WM_CHECK`.
- **Standards are data.** Atoms, window types and states are listed in one
  place (`display.h`). Do not spread `XInternAtom` calls over the code.
- **D-Bus is a guest.** Everything that uses it has to work, or to leave its
  item out, without a bus (see [the part about it](#d-bus)).
- **Decide without X when you can.** What can be decided without a display
  (which buttons a window has, the order of Alt+Tab, parsing a `.desktop`
  file, a search match, a layout computation) belongs in a plain function
  or class with unit tests. Handlers only connect it to X.
- **Be a good X11 citizen.** Check for errors of requests on windows that may
  be already gone (`BadWindow`), grab the server only for short, bounded
  work, and release grabs. Never leave a client window unreachable when the
  window manager exits: give it back to the root window.

## D-Bus

`lib/dbus/` is the whole of D-Bus that the shell knows:

- `Value` and `Message` are plain C++, nothing of libdbus shows in them.
- `Bus` does what has to be done right once: the replies and their time
  limits, the signals, the owners of names, exported objects. Nothing blocks,
  and no function of a caller runs from inside of a function of the bus. A
  signal of a well known name is believed only from the connection that owns
  it, because anybody on a bus may send a signal to anybody. An object that
  uses the bus keeps a `Scope`, so it gets no reply after it is gone. An
  exported object may answer a call later (an agent that asks the user first).
- `Transport` only moves messages. The one of libdbus (`libdbus.cc`) puts the
  descriptors of the connection into the event loop (`FdWatch`) and checks
  every value before libdbus sees it, because libdbus ends the program on one
  that is wrong. What comes in is bounded: a message with more than 100000
  values is refused.
- What is built on it: `Logind` (`lib/wm/logind.*`), `ScreenSaverService`
  (`lib/wm/screen_saver_service.*`, the `org.freedesktop.ScreenSaver` that
  keeps the display on, no X), `PortalSettings`
  (`lib/wm/portal_settings.*`, `color-scheme` of the portal: the backend
  `org.freedesktop.impl.portal.Settings` of `xdg-desktop-portal`, and
  `org.freedesktop.portal.Settings` itself where that portal is not installed,
  no X; the files that make the portal find the backend are in
  `data/xdg-desktop-portal/`), `NotificationService`
  (`lib/wm/notification_service.*`, the `org.freedesktop.Notifications` that
  programs send their notifications to; it is a part of the shell and not a
  process of its own) and the status icons:
  `StatusNotifier` (the watcher and the properties of the items, no X),
  `DbusMenu` (the protocol of their menus, no X), `StatusTray` and `TrayMenu`
  (what is in the panel).
- What a program sends is bounded: the number of items, the sizes of their
  pictures, the entries and the depth of a menu. A file that an item names is
  read only when it is a regular file, so a pipe can't stop the loop.
- The notifications are in three layers, so what matters is tested without X
  and without a bus: `notification.*` (the sizes that a program can't go over,
  its text made safe to draw: markup, control characters and bytes that are no
  UTF-8 are dropped), `NotificationStore` (the numbers, the popups and their
  times, the limits that keep a program that sends too many from filling the
  memory or pushing the others out) and `NotificationService` (the bus: what is
  wrong is an error to the caller and a program is never trusted with a number
  or a size). `notification_view.*` draws the cards, the list and the count.
  A program is told only what concerns its notifications, with a signal to it
  alone.
- The Lua plugins reach the buses through `tiny.dbus`
  (`lib/plugin/dbus_binding.*`, see [Writing plugins](plugins.md#d-bus)). A
  plugin has a connection of its own to the bus, made when it asks, shared with
  the other plugins and separate from the ones of the services above, so a
  plugin that is slow or wrong does not stop logind or the notifications. What
  a plugin starts ends with it, and what it sends is checked as what a program
  sends is.
- The manager knows four interfaces only, `PowerControl` (logind),
  `StatusArea` (the status icons), `IdleInhibitor` (programs that keep the
  display on) and `NotificationCenter` (the store of the notifications and the
  answer of the user). The services of the session bus share one connection.
  `src/main.cc` makes what is behind them in a build with D-Bus, so the linker
  leaves all of it out of a build with `DBUS=no`.
- `lib/wm/` includes no header of libdbus. The tests of it use the bus of
  `tests/fake_bus.h`, so they need no daemon; `tests/dbus/test_libdbus.cc`
  starts a `dbus-daemon` of its own with a private configuration and is
  skipped where there is none.

## Design principles

- A window is closed with `WM_DELETE_WINDOW` first; `XKillClient` is only a
  fallback.
- The state of a window is what the client and the standards say it is
  (`_NET_WM_STATE`, size hints, Motif hints). The frame follows the client,
  not the opposite.
- Behavior is configured, not themed: a small configuration file for key
  bindings and layout is fine, a theme engine is not.
- One look, scalable for high-DPI (`scale` in the configuration). Every size in code
  comes from the theme, never from a literal number.
- Robustness: a misbehaving client must not crash the window manager.
