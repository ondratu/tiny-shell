# TODO-DEMO

Plan of `tiny-demo`, a test application for window managers and desktop
shells: what it has to do, what exists elsewhere, and the steps from the
smallest useful version to a reference application like `gtk3-demo`. The short
items with priorities are in todo.txt and point here. The rules are in
CONTRIBUTING.md.

## Goal

One program that exercises what a window manager and a shell offer to
applications. It is used by hand next to other applications, and by scripts
that send it commands and read the results. It is first proven correct in
GNOME Shell (and another reference window manager for what GNOME lacks), and
only then used to test tiny-shell.

## Principles

1. **Independent of tiny-shell.** It is built on the widgets
   (`libtiny-widgets.a`) and shares no code with `lib/wm/`, `lib/xdg/` and
   `lib/app/`. A bug of the shell must not be repeated in the program that
   tests it. The fakes of the services in the tests of the shell are not used
   either; the stand-in of the transport (`tests/fake_bus.h`) is, because
   the transport is shared.
2. **Written from the specification.** Every feature names its specification.
   Where the reference environment and tiny-shell disagree, the specification
   decides.
3. **Sent is not done.** A result says what was observed (a property that the
   window manager set, a signal that came, a reply). What a client cannot see
   (is a banner on the screen?) is reported as `manual`, never as `ok`.
4. **Missing is not broken.** A service or an atom that the environment does
   not offer gives `unsupported`, with the reason.
5. **Everything is a command.** A control of the window runs the same command
   that a script runs, so what is tested by hand is what is tested by scripts.
6. **Optional D-Bus.** Without `DBUS` the D-Bus commands are `unsupported`;
   the rest works.

## What exists elsewhere

Looked up in December 2026 (web search, and the contents of Debian packages).
No program was found that covers windows, the tray, notifications and the
idle inhibition together and can be driven by scripts. Not all of the web was
searched, and the programs below were not run.

| Program | What it covers | Why it is not enough |
|---------|----------------|----------------------|
| `mutter-test-client` and `mutter-test-runner` (Debian `mutter-51-tests`) | windows, stacking, scripted by a small command language | the runner is Mutter itself, the assertions are inside of it; nothing of the desktop services |
| [Openbox `tests/`](https://github.com/danakj/openbox/tree/master/tests) | about 45 small C programs, one behavior each: modal, urgent, strut, gravity, fullscreen, size hints | run and judged by hand; X11 windows only |
| [`metacity-window-demo`](https://manpages.ubuntu.com/manpages/xenial/man1/metacity-window-demo.1.html) | kinds of windows | by hand; not in the current Debian packages of metacity |
| [libportal tests](https://github.com/flatpak/libportal/tree/main/portal-test) (`libportal-tests-gtk4`) | the XDG desktop portals | portals only, not the interfaces that tiny-shell implements |
| [portal-test](https://github.com/matthiasclasen/portal-test), [xdg-portal-test-kde](https://github.com/KDE/xdg-portal-test-kde), ASHPD Demo | portals | the same; Flatpak oriented |
| [Door Knocker](https://flathub.org/en/apps/xyz.tytanium.DoorKnocker) | which portals are there | only the availability |
| `gtk3-demo`, `gtk4-demo` | widgets, some window kinds | a demo of a toolkit; the shape that we want to copy |
| `notify-send`, `wmctrl`, `xdotool`, `xprop`, `busctl`, `python3-dbusmock` | one thing each | tools, not a test application; useful as a second opinion and in the tests of `tiny-demo` |

Conclusion: nothing found replaces `tiny-demo`. The Openbox tests are a good
list of cases for the window part, `mutter-test-client` a good model of the
commands, and the tools of the last row check `tiny-demo` itself.

## Architecture

- `src/demo.cc`: only `main()`.
- `lib/demo/`: the program, its window and loop, the logic (command parser,
  registry, results) and the clients of the protocols, so that all of it has
  tests. A library of its own; `make layers` also checks that it includes nothing from `wm/`,
  `xdg/`, `app/` and `plugin/`.
- `lib/dbus/` is reused: it is a generic transport over libdbus that depends
  only on the timers and the descriptors of the widgets. The protocols on top
  of it (notifications, status icon, inhibition) are written anew. The price:
  a bug in the transport would be shared; the reference environment and
  `busctl monitor` would show it.
- The window is a `tiny::XftWindow` with a loop of its own (`poll` over X,
  `Timers`, `FdWatch`), because `run()` waits for X events only. More than one
  window (dialogs) needs a small dispatcher by window.
- Widgets that the toolkit lacks and that `tiny-demo` needs go into the
  toolkit with tests: a switch, a multi-line text view (log, source), later an
  editor.
- Built by `make demo`. Not a part of the size of the shell, not installed by
  `make install`.
- X11 only, as the toolkit is. In a Wayland session it runs through Xwayland,
  and the report says so.

## Interface for scripts

```
tiny-demo                              # the window
tiny-demo --run 'notify send summary=Hi; sleep 1'
tiny-demo --script cases/tray.td       # one command a line
tiny-demo --listen [SOCKET]            # the window and a control socket
tiny-demo ctl [-s SOCKET] tray add     # send one command to a running one
tiny-demo list                         # commands and their arguments
```

- The socket is a Unix socket, by default
  `$XDG_RUNTIME_DIR/tiny-demo-$DISPLAY.sock`, mode 0600. No TCP: another
  machine uses `ssh host tiny-demo ctl ...`, which brings the authentication
  that a network port would need.
- A request is a line (`command key=value ...`), a reply is one line of JSON:
  `{"status":"ok","data":{...}}`. The status is `ok`, `fail`, `unsupported`,
  `manual` or `error` (a wrong command). Events (`notification.closed`,
  `tray.activated`) are lines with `"event"`.
- `wait EVENT timeout=5` and `expect KEY=VALUE` make a script a test without
  another program.
- Exit status: 0 all passed, 1 a check failed, 2 a wrong command or script,
  3 no display, no font or no connection. `--strict` counts `unsupported` as failed,
  `--report FILE` writes all results.
- `--headless` shows no main window; the commands make their own windows.
- Objects that a script makes have names (`window open name=a type=dialog
  parent=main`), and all are removed at the end.

## Features

"Check" is what the program can observe itself.

### Asked for first

| Command | Specification | Check |
|---------|---------------|-------|
| `tray add/remove` (`kind=sni`) | StatusNotifierItem and `com.canonical.dbusmenu` | the watcher lists the item; `Activate`, the menu calls arrive. The icon itself: manual |
| `tray add/remove` (`kind=xembed`) | System Tray Protocol, XEMBED | the owner of `_NET_SYSTEM_TRAY_S0`, `XEMBED_EMBEDDED_NOTIFY`, the new parent, a click |
| `notify send/close/caps` (summary, body, actions, urgency, timeout, icon, replace) | Desktop Notifications 1.2 | the id, `NotificationClosed` with its reason, `ActionInvoked`; the look: manual |
| `inhibit on/off` | `org.freedesktop.ScreenSaver` (Idle Inhibition) | the cookie. In GNOME also `org.gnome.SessionManager.IsInhibited(8)`; elsewhere "the screen did not lock" is manual, with a countdown that shows the idle time |
| `dialog open modal=1` | `WM_TRANSIENT_FOR`, `_NET_WM_STATE_MODAL`, `_NET_WM_WINDOW_TYPE_DIALOG` | the state stays, the stacking is above the parent, the focus stays in the dialog |
| `theme set light/dark` | the theme of the toolkit | the window repaints; manual |
| `theme query/follow` | XSETTINGS, `org.freedesktop.portal.Settings` `color-scheme` | the values and their changes. There is no standard way for an application to change the theme of the desktop |

### What window managers implement

- `wm info`: the name of the manager, `_NET_SUPPORTED`, the desktops, the
  monitors, the session type.
- States: maximize, fullscreen, minimize, above, below, sticky, shade, skip
  taskbar, demands attention and the urgency hint (`_NET_WM_STATE`, read back).
- Window types (dialog, utility, toolbar, splash, dock, desktop, notification),
  override redirect, input only windows.
- `WM_NORMAL_HINTS` (minimum, maximum, increments, aspect), gravity, a
  position asked for, `_NET_MOVERESIZE_WINDOW`, `_NET_WM_MOVERESIZE`.
- Focus: `_NET_ACTIVE_WINDOW`, input models, `_NET_WM_USER_TIME`,
  `WM_TAKE_FOCUS`.
- Struts (partial, with start and end), the work area.
- `_NET_WM_PING` and a freeze, `WM_DELETE_WINDOW`, `_NET_WM_PID`.
- Titles (UTF-8, long), icons (`_NET_WM_ICON`, sizes, alpha), `WM_CLASS`,
  window groups.
- `_NET_WM_SYNC_REQUEST`, startup notification, selections and the clipboard,
  XSETTINGS.

### What is planned in tiny-shell and not there yet

Taken from TODO, TODO-DBUS.md and todo.txt. The program implements the client
side from the specification, so the case is ready before the feature is.

- Notifications (also the balloons of the XEmbed tray, `BEGIN_MESSAGE`).
- Status icons: tooltip, overlay icon, animated attention icon, icons and
  keys of menu entries, `ProvideXdgActivationToken`; ARGB visual of the tray.
- `DBusActivatable`: a desktop file of `tiny-demo` and
  `org.freedesktop.Application` (`Activate`, `Open`, `ActivateAction`).
- Virtual desktops (`_NET_NUMBER_OF_DESKTOPS`, `_NET_WM_DESKTOP`),
  `_NET_SHOWING_DESKTOP`.
- Partial struts, `color-scheme` of the portal,
  `org.gnome.SessionManager.Inhibit`.

## Reference environments

| Part | Reference | Note |
|------|-----------|------|
| Notifications, inhibition, status icons, portal settings, activation | GNOME Shell | status icons need the AppIndicator extension |
| Windows | GNOME Shell through Xwayland, and an EWMH manager in a native X session or Xephyr (Openbox or Xfwm4) | Mutter under Wayland is not a full X11 reference: struts, the XEmbed tray and some positions behave differently |

Each result of a run in a reference is saved (`--report`) with the name and
the version of the environment, in `tests/demo/reference/`. A run in
tiny-shell is compared with them. A difference between two references is
settled by the specification and written down next to the case.

## Steps

Every step ends with tests (`make check`), a page in doc/ and a run in the
reference environment. A feature is "proven" only after that run.

### 1. Skeleton
- [x] `make demo`, `src/demo.cc`, `lib/demo/`, the layer check.
- [x] Command parser and registry, results as JSON, exit statuses.
- [x] `--run`, `list`; `wm info`; an empty window.

### 2. The smallest useful version
- [ ] A window with one row per feature: a switch or a button, and the last
      result. A switch widget in the toolkit.
- [x] `notify send/close/caps` and its signals.
- [x] `inhibit on/off`.
- [x] `dialog open modal=0/1`.
- [x] `theme set`.
- [ ] `tray add/remove`, first `kind=sni`, then `kind=xembed`, each with a
      small menu.
- [ ] Checked by hand in GNOME Shell.

### 3. Automation
- [ ] `--listen`, `ctl`, events, `wait`, `expect`, `--script`, `--report`,
      `--headless`.
- [ ] Tests of the program against the fake bus and Xvfb without a window
      manager; a notification server of `python3-dbusmock` as an optional test.
- [ ] A log of commands, replies and events in the window (a text view widget).
- [ ] A countdown of the idle time (XScreenSaver extension) next to an
      inhibition, where only a person can see whether it holds.

### 4. Reference
- [ ] Scripts of all cases of steps 2 and 3, run in GNOME Shell, reports saved.
- [ ] The first run in tiny-shell (Xephyr), the differences go to todo.txt of
      the side that is wrong.

### 5. Windows
- [ ] The list "What window managers implement", with the Openbox tests as a
      checklist.
- [ ] Take over `examples/dialogs.cc`, `freeze.cc`, `tray_icon.cc`, `menu.cc`
      and `demo.cc` and remove them (doc/configuration.md mentions
      `tray_icon`). `password.cc` and `applications.cc` stay: they try a
      library, not the window manager. `input_only.cc` tries a class of the
      shell; its case is written anew.
- [ ] Reference runs in the X11 manager.

### 6. Planned features
- [ ] The list "What is planned in tiny-shell", one by one, each before or
      together with the feature in the shell.

### 7. A demo application like gtk3-demo
- [ ] A list of cases in categories on the left, with a search.
- [ ] For each case a description, the link to the specification, the
      controls, the result and the log, and the script that does the same
      (copy it, run it).
- [ ] "Run all" with a summary, export of the report, comparison with a saved
      reference.
- [ ] Icon, desktop file, screenshots, a page of the web site, optional
      `make install-demo`.

### 8. Widget playground in Lua (not judged yet)
A page with a source editor and a "Run" button: a script makes widgets of the
toolkit in a window next to it, errors are shown under the editor. Needs
- a multi-line editor widget (cursor, selection, clipboard, scrolling, input
  method), which is the biggest part;
- a Lua binding of the widgets. The binding of the plugins is made for the
  panel and lives in the shell library, so either a binding of the widgets is
  written below both, or the playground has its own;
- examples of every widget, runnable as tests (`--script`);
- limits: a script runs with the rights of the user, an endless loop must be
  stopped (instruction hook).

Optional (`LUA`), after step 7. It first needs a decision whether the binding
becomes a public interface of the toolkit.

## Decisions

- `lib/dbus/` is reused (the transport only), the protocols on top of it are
  written anew.
- The control interface is the Unix socket and its line protocol; there is no
  D-Bus interface and no network port.
- `tiny-demo` is built by `make demo` and not installed. Installing and
  packaging it is decided with step 7.
