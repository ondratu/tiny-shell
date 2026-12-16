# TODO-DBUS

Plan for the communication of the shell with applications: the missing X11
properties (ICCCM, EWMH, XSETTINGS) and the optional D-Bus interface. The short
items with priorities are in todo.txt and point here; this file keeps the
reasons and the details. The rules are in CONTRIBUTING.md.

D-Bus does not replace ICCCM and EWMH. They stay the base of the communication
between a window and the window manager. D-Bus adds what X11 does not have or
does badly: services of the session (sleep, lock, inhibit), notifications,
status icons of modern applications and activation of applications.

## What is there

The base (`lib/dbus/`, `make DBUS=auto|yes|no`, see
[doc/developers/architecture.md](doc/developers/architecture.md#d-bus)), logind
(the lock before a sleep, `loginctl lock-session`, the power items of the main
menu), the status icons of applications (StatusNotifierItem and
`com.canonical.dbusmenu`) and `org.freedesktop.ScreenSaver` (`Inhibit` and
`UnInhibit`, see [doc/configuration.md](doc/configuration.md#videos-and-presentations)).

## Order of work

1. **`org.freedesktop.Notifications`**: done, see below for what is left.
2. **`org.freedesktop.Application` activation** in the launcher and the dock
   (`DBusActivatable=true`).
3. **The D-Bus binding of the Lua plugins** (see TODO), then the network plugin
   over NetworkManager.
4. **`org.freedesktop.portal.Settings`** (`color-scheme`) after the switching of
   themes is done.

Item 2 is in todo.txt. The others wait until they are needed.

## D-Bus services

### Session and the system (logind, inhibitors)
- logind, what is left: `Inhibit` locks of others are logind's business, but the
  shell does not show why it refused to sleep; the session is not "ended
  properly" (`TerminateSession`); not tried with elogind and on a computer with
  a lid.
- `org.gnome.SessionManager.Inhibit`: the way of GNOME applications to ask not
  to blank the screen; it could feed the same `IdleInhibitor` as
  `org.freedesktop.ScreenSaver`. Worth it only if a program is found that has no
  other way.

### Notifications (`org.freedesktop.Notifications`)
Done: `NotificationService` (`Notify`, `CloseNotification`,
`GetCapabilities`, `GetServerInformation`, `NotificationClosed`,
`ActionInvoked`, `ActivationToken`), the cards in the corner (the icon and the
name of the program, a cross, the summary in bold, the picture `image-data` or
the icon `app_icon` from the theme), the buttons of the actions, the count
beside the clock and the list that it opens. What is left:
- Sounds. `image-path` stays unsupported on purpose: a program could name any
  file of the user.
- The look of the settings: where the cards are, how many, how long; do not
  disturb.
- The `resident` hint and the `x-canonical-private-synchronous` style of
  replacing, `category` and `desktop-entry`.
- Links in a body (`<a href>`); the markup is dropped now.
- It should also replace the balloon texts of the XEmbed tray
  (`BEGIN_MESSAGE`): modern applications do not use them.
- The list opens as a menu; a window with the body of all the lines and the age
  of them would read better.

### Activation of applications (`org.freedesktop.Application`)
- Applications with `DBusActivatable=true` in the desktop file are started by
  `Activate`, `Open` and `ActivateAction` and not by `Exec`. Without it such
  applications start twice or not at all. Matters for the launcher and the dock.
- `org.freedesktop.FileManager1.ShowItems` for "Show in folder".

### Settings and themes
- `org.freedesktop.portal.Settings`: applications read `color-scheme`
  (dark/light). The theme switch then reaches GTK4 and Electron, which plain X11
  cannot do. Backends of the other portals (screenshot, file chooser) are not the
  business of a window manager.

### Panel applets (later, with the Lua plugins)
- MPRIS (`org.mpris.MediaPlayer2.*`) as a client: the player in the panel,
  Play/Pause/Next and the media keys (a plugin takes them with `tiny.on_key`).
- `org.freedesktop.UPower` (battery), `org.freedesktop.NetworkManager`,
  `org.bluez`: clients for applets. This is a panel, not a window manager.
- **The network plugin over `org.freedesktop.NetworkManager`.** The plugin
  `network` (data/tiny-shell/plugins/network, `nm.lua`) talks to NetworkManager
  through `nmcli` now, with a few things that D-Bus does better and that the
  move is for:
  - The password of a new Wi-Fi goes to `nmcli --ask` on its standard input
    (not in the arguments, where `ps` shows it). Over D-Bus the plugin passes
    the secret in `AddAndActivateConnection`, and answers
    `GetSecrets` of a saved network as a **secret agent**
    (`org.freedesktop.NetworkManager.SecretAgent`), so the shell asks for the
    password the way GNOME does, also for a network that is already saved.
  - `StateChanged`, `PropertiesChanged` of the devices and `AccessPointAdded` /
    `AccessPointRemoved` replace the polling (every 10 seconds, every 3 seconds
    while the window is open) and the guessing of the end of a scan.
  - Hidden networks (`hidden = true`), the login of an enterprise network
    (802.1X: user, password, certificates) and VPN, which `nmcli` does with long
    lists of arguments, are properties of a connection.
  - The permissions (`GetPermissions`) are asked for what the user may do
    instead of the table that `nmcli general permissions` prints.
  The plugin keeps its backends apart (`view.lua` knows nothing about them), so
  `nm_dbus.lua` is one more file; `nm.lua` stays for a system with `nmcli` and
  no D-Bus session. It needs the generic binding for plugins (`tiny.dbus.call`,
  `get_property`, `subscribe`, a method that is called by the bus for the agent).

## X11 properties

Found by comparing the code with EWMH, ICCCM and the common extensions. What
is not implemented yet:

| Property | Why it waits |
|----------|--------------|
| the dock marks a starting application | the startup notification has the data (name, icon, `WMCLASS`), the dock does not draw it |

Not needed, because the shell is not a compositor: `_NET_WM_BYPASS_COMPOSITOR`
and `_NET_WM_OPAQUE_REGION` are hints for a compositor that runs next to the
shell, which reads them from the client windows itself (see wont.md).

Every new property needs a test (CONTRIBUTING.md) and a line in
`_NET_SUPPORTED` when it is a property that the shell announces.
