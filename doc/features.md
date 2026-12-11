# Features

What is implemented. What is planned is in the [roadmap](roadmap.md), and a
comparison with other window managers is in the [comparison](comparison.md).

- **Window manager:** reparenting frames drawn by tiny-shell, with a title bar
  (the title and the minimize, maximize and close buttons), a border and edges to resize by.
  - Move and resize with the pointer (the title bar, the edges and the
    corners), maximize, fullscreen (F11), minimize, shade (a double click on
    the title bar), dialogs and modal dialogs, a window switcher.
  - The **window menu** (see [the window menu](usage.md#the-window-menu)) for everything that has no button.
  - Windows that were there before the manager started are adopted, and clients
    survive a crash of the manager and are given back when it exits.
  - Applications that stop responding are found by `_NET_WM_PING`, and the user
    chooses to wait or to force them to quit.
  - A window that supports `_NET_WM_SYNC_REQUEST` is not given a new size by the
    edges (or by `_NET_WM_MOVERESIZE`, also windows without a frame) before it
    has drawn the last one, and the size that waited is shown as soon as it has,
    not at the next move of the pointer.
- **Standards:** programs need to know nothing about tiny-shell.
  - ICCCM and EWMH: window states, types and layers; struts and a work area that
    follows docks coming and going; the active window and focus stealing
    prevention; frame extents; the client lists; the requests of a client to
    move, resize and restack its window (`_NET_WM_MOVERESIZE`,
    `_NET_MOVERESIZE_WINDOW`, `_NET_RESTACK_WINDOW`) and to show its window menu
    (`_GTK_SHOW_WINDOW_MENU`); fullscreen over several
    monitors (`_NET_WM_FULLSCREEN_MONITORS`); show desktop
    (`_NET_SHOWING_DESKTOP`) and the name of the desktop; the geometry of the
    dock icon of a window (`_NET_WM_ICON_GEOMETRY`). Menus, tooltips,
    notifications, combo lists and drag pictures get no frame and no focus and
    stay above the windows.
  - Startup notification: the pointer is busy while an application starts (see
    [Using the shell](usage.md#startup-notification)).
  - GTK windows that draw their own title bar (`_GTK_FRAME_EXTENTS`) are placed
    by their visible part, not by their shadow.
  - XSETTINGS (the theme, the font, the DPI and the cursor theme for GTK and Qt, see [Configuration](configuration.md#settings-for-gtk-and-qt-xsettings)),
    `_MOTIF_WM_HINTS` (functions and decorations), Desktop Entry and the Icon
    Theme specification (PNG, SVG, XPM).
- **Shell:** top panel with the logo, which opens the main menu (About,
  Settings, Applications, Terminal, Force Quit, Suspend, Hibernate (locking the
  screen first), Restart, Shutdown, Lock Screen, Logout), the button
  Applications with the installed applications in groups by their categories
  (Favorites first), the
  date and time at its right end (the names and the order follow `LANG`), the
  system tray (the icons of programs, left of the clock: XEMBED, and with D-Bus
  the [status icons](configuration.md#status-icons-of-applications) of modern
  applications, StatusNotifierItem, with their menus), a dock with one icon
  for every application (a dot under it for every window, also for an
  application that is not a favorite) and the favorite applications, which stay
  there when they do not run and can be moved by the mouse; the dock hides under
  the active window and the bottom edge of the screen shows it (or it is always
  shown, or never), its bar can be half height or none, with the icons
  cut to their shape; a run dialog (Alt+F2, Tab completes the name of a program
  from `PATH`, read in the background when the dialog opens: the first Tab adds
  what all the matching programs share, the next ones walk through them), a full screen launcher with search (Super). Their
  text field has a cursor (the arrows, Home, End, Delete and a click); Ctrl+V,
  Shift+Insert and the middle button paste, Ctrl+C copies the text.
- **Window switcher:** Alt+Tab shows, while Alt is held, a panel in the middle
  of the screen with an icon and the name of every running application (once,
  with a dot for every window when it has more); the window is switched when Alt
  is released, so the cursor can also stay where it was. The applications are
  ordered by the use of their windows (the most recently used first), so Alt+Tab
  alone goes to the window used before. Tab and Shift+Tab or the left and right
  arrows move the cursor, the down arrow shows the windows of the application
  with big icons and their titles (the left and right arrows choose one, Tab
  still moves between the applications) and the up arrow goes back; Escape
  cancels. Alt+; is the same for the windows of the current application only. It
  is taken only from the keys that type a semicolon without Shift or AltGr (in
  every group of the layout), so Alt with the other keys, also the ones that
  give `;` with a modifier, stays for the applications. The shortcuts of the
  shell (Alt+Tab, Alt+F2, Alt+F4, Alt+Space, Alt+;, Super, Super + L,
  Super + T and Super + D) follow a change of the keyboard layout. Super + T
  starts a terminal, Super + D shows the desktop (the top left corner of the
  screen can do it too, see `[desktop]`).
- **Keyboard:** `[keyboard]` sets the layouts (up to four, with their variants)
  and the keys that switch them, the shell applies it with `setxkbmap` at the
  start and on `--reload`; the layout in use can be shown in the panel, next
  to the clock, with a menu to switch (`indicator = yes`); `tiny-settings` has a
  list of the layouts of the system and a list of the shortcuts of the shell.
- **Multiple monitors:** the monitors come from RandR and are numbered from the
  left; the panel, the dock, the launcher and the dialogs are on the primary one
  (chosen in the settings), a window is maximized and made fullscreen on its own
  monitor, and each monitor has its own work area. The secondary monitor can be
  put on one side of the primary one, and the number of every monitor can be
  shown in its corner (see [Configuration](configuration.md#multiple-monitors)).
- **Settings:** `tiny-settings`, a small form with the sections Appearance,
  Fonts, Panel & Dock, Displays, Keyboard, Power, Applications, Session, Security and
  Plugins, each with an icon, that changes the font, the
  rendering of text (antialiasing, hinting, subpixel order), the scale, the
  wallpaper, the mode of the dock, the format of the clock, the icons of
  programs in the panel, the monitors, the time to switch the display off, the
  time to lock the screen after that, the lock before a sleep, the commands of
  the main menu and the terminal in the configuration file of the user. Values
  are changed in place; what has a page of its own (layouts, shortcuts,
  commands, programs of the autostart) shows a summary and a button (see
  [Applications](applications.md#settings)).
- **Power saving of the display:** `[display] off_after` switches the display
  off after a time without input, it is Display off in `tiny-settings`. The
  shell covers the screen with a black window and, with DPMS, the X server
  switches the display off as well; `[display] dpms = no` leaves DPMS alone,
  for the drivers where it does nothing or hangs the machine (see
  [Configuration](configuration.md#the-power-saving-of-the-display)).
  Browsers and video players keep the display on and the screen unlocked while
  they play, through `org.freedesktop.ScreenSaver` of D-Bus (see
  [Videos and presentations](configuration.md#videos-and-presentations)).
- **Screen lock:** `tiny-lock` (Super + L, the main menu, or `[lock] delay`
  minutes after the display goes off) asks for the password of the
  system through PAM, a checker such as `unix_chkpwd`, or the small
  `tiny-lock-pwcheck`; only the last one has any privileges. It covers every
  monitor, follows a change of the monitors, goes dark when the display would be off
  and is started again if it dies (see [Screen lock](lock.md)). With logind the
  screen is locked also before a sleep that the main menu did not start, such as
  a closed lid, and by `loginctl lock-session`.
- **Wallpaper:** `tiny-wallpaper` draws a PNG or JPEG as the background of the
  root window (fill, center or tile) and publishes it in `_XROOTPMAP_ID`, so a
  transparent terminal can show it; tiny-shell runs it at the start and when the
  screen changes its size (see [Configuration](configuration.md#wallpaper)).
- **Fonts:** `tiny-fonts`, a small program that lists the fonts of the system
  and shows a specimen of each one (see [Applications](applications.md#fonts)).
- **Icons and wallpapers:** a set of symbolic icons (the logo, the buttons of a
  window, the launcher, an application without an icon), the icons and desktop
  files of `tiny-settings` and `tiny-fonts` (so the launcher lists them and the
  dock shows their icons) and wallpapers for the light and the dark style,
  installed by `make install` (see [Installation](install.md#installation)).
- **Look:** two built-in themes, dark (the default) and light, chosen by
  `[theme] style` or in `tiny-settings`, or by the time of day (`style = auto`
  with `light_from` and `light_to`), and switchable while the shell runs
  (the actions `theme-dark`, `theme-light` and `theme-toggle`, and the plugin
  Theme with a button in the panel; no key is bound to the actions yet, see the
  key bindings in the plan). The theme
  changes everything the shell draws, the title bars of the windows too, and
  the small programs (settings, fonts, about, the lock screen) start in it. The
  panel, the dock, the launcher and the lock screen each have a style of their
  own, `[panel] style`, `[dock] style`, `[launcher] style` and `[lock] style`:
  `auto` follows the theme, `light` and `dark` keep that look in
  any theme (a dark panel and dock over a light desktop, for example).
- **Session:** a session file for display managers and the script
  `tiny-shell-session` that prepares the environment, the programs of
  `~/.config/autostart` (XDG Autostart) start with it (`tiny-settings` lists
  them and switches each on and off), and Logout, Restart and
  Shutdown ask the programs to close first, so that they can ask for the unsaved
  work (see [The session](session.md)).
- **Actions:** the menu items and the shortcuts run actions by name (`logout`,
  `run-dialog`, `launcher`, `next-window`, `show-desktop`, `window-menu`,
  `exec:<command>`...),
  and the panel has slots for small widgets of plugins (see Plugins).
- **Plugins:** small programs in Lua that add to the panel: a text or a button
  with a timer, a program that runs in the background, a file that is read, JSON
  from a web service. They are found like the extensions of GNOME Shell (in
  `~/.local/share/tiny-shell/plugins` and in the data directories of the
  system, a plugin of the user replaces a system one), each one is switched on
  and off alone and can have settings, which `tiny-settings` shows in the
  section Plugins. Optional at build time (`make LUA=no`).
- **The window of a plugin** can have rows that are clicked, a field for a
  password, the faders of a mixer (a level, a balance and a mute button, used
  with the mouse, the wheel and the keyboard) and a scrolled list. A plugin can
  also react to the wheel over its button, take the special keys of a keyboard
  (the volume, the brightness) and show an on-screen display at the bottom of
  the screen.
- **Plugins that come with the shell** (Linux, FreeBSD, OpenBSD and NetBSD; see
  [Plugins](plugins.md)):
  - the battery: an icon that follows the charge, with a bolt while it is on
    mains;
  - the network: a cable or the Wi-Fi with the strength of the signal; a click
    lists the adapters with their addresses and the Wi-Fi networks in range and
    connects to one (with NetworkManager);
  - the volume: the wheel over the speaker and the keys of the volume change
    it (and the mute keys mute the output and the microphone), a click opens a mixer
    with the balance, the microphone, the programs that play and the choice of
    the device;
  - the brightness: the keys of the brightness change it and show it, and on
    a computer with a backlight a sun in the panel changes it by the wheel and
    opens a slider (the icon can be switched off);
  - the theme: a moon or a sun that shows the style in use (a half circle for
    the style by the time of day); a click goes through the dark colors, the
    light colors and the time of day;
  - the weather: the symbol and the temperature, a click opens the details and
    the forecast;
  - the system monitor: the load of the processor, the memory, the swap and the
    speed of the network, each of them can be switched off.
- **Other:** one `poll()` event loop for X events, signals and timers (finished
  children are collected by a `SIGCHLD` handler), commands of Restart,
  Shutdown, Suspend and Hibernate (by logind where it runs), a configuration file
  (scale, commands, favorites of the dock),
  taking over from another window manager (`--replace`) and handing over to one,
  Super + mouse moves a window, scaling of the whole theme for high-DPI screens,
  unit tests of the toolkit and the window manager against Xvfb.
