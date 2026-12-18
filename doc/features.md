# Features

What is implemented. What is planned is in the [roadmap](roadmap.md), and a
comparison with other window managers is in the [comparison](comparison.md).

- **Window manager:** frames with a title bar, minimize, maximize and close
  buttons and edges to resize by; move and resize with the pointer, maximize,
  fullscreen (F11), minimize, roll up, dialogs, the
  [window menu](usage.md#the-window-menu). Windows survive a restart or a crash
  of the manager. An application that stops responding can be forced to quit.
- **Standards:** ICCCM, EWMH, Desktop Entry, Icon Theme, XSETTINGS, startup
  notification and the system tray, so ordinary programs and tools work without
  knowing tiny-shell. GTK windows with their own title bar are placed correctly.
- **Panel:** the [main menu](usage.md#the-main-menu), the
  [menu of the applications](usage.md#the-menu-of-the-applications), the
  [system tray](configuration.md#the-system-tray) with the status icons of
  applications, the keyboard layout, the clock with its calendar and the
  [notifications](usage.md#notifications-of-programs) of programs.
- **Dock:** one icon for each application with a dot for each window, the
  favorites, hiding under windows; see
  [the dock](usage.md#the-dock-and-the-favorite-applications).
- **Launcher and run dialog:** a full screen grid with search (Super), a run
  dialog with completion (Alt+F2).
- **Window switcher:** Alt+Tab by applications and their windows, Alt+; for the
  windows of one application.
- **Keyboard:** up to four layouts with their switch keys, an indicator in the
  panel; the shortcuts work in every layout.
- **Multiple monitors:** the shell on the primary monitor, windows maximized on
  their own monitor, the position of the secondary monitor.
- **Look:** a dark and a light theme, or by the time of day; the panel, the dock,
  the launcher and the lock screen can each keep their own; scaling for
  high-DPI screens; GTK and Qt programs follow the theme.
- **Power:** the display off after a time without input, kept on while a video
  plays; suspend, hibernate, restart and shutdown, with logind or commands.
- **Programs:** [`tiny-settings`](applications.md#settings),
  [`tiny-fonts`](applications.md#fonts), `tiny-wallpaper`, `tiny-about` and the
  [screen lock](lock.md) `tiny-lock`.
- **Session:** a session for display managers, autostart programs, and logout
  that lets programs save their work; see [The session](session.md).
- **Plugins:** in Lua, with
  [nine of them](plugins.md) included: battery, network, bluetooth, removable
  media, volume, brightness, theme, weather and a system monitor. Optional at build time.
- **Systems:** Linux (glibc and musl), FreeBSD, OpenBSD and NetBSD.
