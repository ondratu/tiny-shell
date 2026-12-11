# tiny-shell

A very small and light window manager and desktop shell for X11, written
directly on top of Xlib.

*tiny-shell* is meant to be a tiny alternative to GNOME Shell: a reparenting
window manager with a panel, a dock, a menu and a launcher, in C++
that needs nothing but libX11 and a couple of light X libraries (Lua and D-Bus
are optional). It targets embedded Linux systems that run Xorg, and it is also a
proof of concept: a way to learn Xlib properly and to squeeze out of it as much
as it can give.

**Status:** a working prototype that you can use as your window manager. See the
[features](features.md) for what is there and the [roadmap](roadmap.md) for what
is planned.

![The desktop of tiny-shell](static/screenshots/desktop-day.png)

## What it is

- A reparenting window manager with title bars, buttons and borders drawn by
  tiny-shell itself.
- A small shell around it: a panel with the main menu, the clock and the icons
  of programs, a dock, a launcher with search and a run dialog.
- A few small programs: settings, a font viewer, wallpapers and a screen lock.
- Plugins of the panel written in [Lua](plugins.md).
- Freedesktop.org standards implemented as faithfully as possible (ICCCM, EWMH,
  Desktop Entry, Icon Theme), so that ordinary applications just work.
- A tiny widget toolkit (`lib/`, the library `libtiny-widgets.a`), made of plain
  X windows and Xft text, loosely inspired by GTK. It exists to serve the shell
  and its programs, not to be reused: it knows nothing about window management.

## What it is not

- Not a desktop environment. No file manager and no desktop icons. The session
  starts the autostart programs and lets them save their work at logout, but
  it does not restore them at the next login (not decided yet, see the
  [roadmap](roadmap.md)).
- Not a compositor. No transparency, shadows or animations.
- Not a Wayland compositor and not planned to be one. X11 on Xorg only.
- Not a replacement for a full GNOME or KDE session on a desktop computer.
- Not themable to the last pixel. There are two looks, dark and light, which can
  be scaled and configured within reason.

## Where to go next

- [Installation](install.md): build it, install it, try it in a nested X server.
- [Using the shell](usage.md): the panel, the dock, the launcher, the keys.
- [Configuration](configuration.md): the ini file and what it can change.
- [Applications](applications.md): the settings, the font viewer and the rest.
- [Features](features.md) and the [comparison](comparison.md) with Openbox,
  Blackbox, Fluxbox, LXDE, Xfce and GNOME.
- [Screenshots](screenshots.md), the [download](download.md) page and
  [more links](more.md).
- [For developers](developers/index.md): the rules of the project and the
  architecture.

## Technology

- Written in C++17 (without RTTI), built with GNU make; two static libraries,
  the widgets and the shell
- [Xlib](https://www.x.org/releases/current/doc/libX11/libX11/libX11.html), Xft
  (with fontconfig and FreeType, which Xft needs anyway), Xrender and Xext (the
  SYNC extension); Lua for the plugins and libdbus-1 are optional
- Tests use [googletest](https://github.com/google/googletest) and Xvfb

## License

tiny-shell is released under the
[BSD 2-Clause License](https://github.com/ondratu/tiny-shell/blob/master/LICENSE).
