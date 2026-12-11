# tiny-shell

A very small and light window manager and desktop shell for X11, written
directly on top of Xlib.

*tiny-shell* is meant to be a tiny alternative to GNOME Shell: a reparenting
window manager with a panel, a dock, a menu and a launcher, in a few thousand
lines of C++ that depend on nothing but libX11 and a couple of light X
libraries. It targets embedded Linux systems that run Xorg, and it is also a
proof of concept: a way to learn Xlib properly and to squeeze out of it as much
as it can give.

> **Status:** a working prototype that you can use as your window manager.

## What you get

- **Windows:** frames with title bars, move, resize, maximize, minimize, shade,
  a window menu and an Alt+Tab switcher, following ICCCM and EWMH.
- **Shell:** a panel with the main menu, a menu of the applications in groups,
  the clock and the icons of programs (also the status icons of modern
  applications), a dock with favorites, a full
  screen launcher with search and a run dialog.
- **Around it:** a settings program, a font viewer, wallpapers, several monitors
  and a dark and a light theme (also by the time of day).
- **Power and privacy:** a screen lock, suspend and hibernate, and a display
  that goes off when you are away, but stays on while a browser or a video
  player plays a film.
- **Plugins** in Lua for the panel; a battery, a network with Wi-Fi, the volume
  with a mixer and its keys, the brightness with its keys, the weather, a
  system monitor and a button for the dark and the light theme come with it.

The complete list is in [Features](doc/features.md), more pictures are in the
[screenshots](doc/screenshots.md).

![The desktop of tiny-shell](doc/static/screenshots/desktop-day.png)

## Documentation

The documentation is in [doc/](doc/) and is published as a web site at
<https://ondratu.github.io/tiny-shell/>.

| Page | What is in it |
| ---- | ------------- |
| [Installation](doc/install.md) | requirements, build, install, trying it in a nested X server |
| [Using the shell](doc/usage.md) | the panel, the dock, the launcher, the window menu, the keys |
| [Configuration](doc/configuration.md) | the ini file, XSETTINGS, the tray and the status icons, sleep and logind, the power saving of the display, monitors, the command line |
| [Applications](doc/applications.md) | `tiny-settings`, `tiny-fonts`, `tiny-about`, `tiny-wallpaper` |
| [Plugins](doc/plugins.md) | Lua plugins of the panel (the battery, the network, the volume, the brightness, the system monitor, the theme, the weather), where they are, how to switch them on and set them |
| [The session](doc/session.md) | starting a session, the autostart programs and their switches, logout that lets programs save their work |
| [Screen lock](doc/lock.md) | `tiny-lock`: the password of the system, locking when idle, PAM, fingerprints, systems without PAM |
| [Features](doc/features.md) | everything that is implemented |
| [Comparison](doc/comparison.md) | tiny-shell next to Openbox, Blackbox, Fluxbox, LXDE, Xfce and GNOME |
| [Roadmap](doc/roadmap.md) | what is planned |
| [For developers](doc/developers/index.md) | the rules, the architecture, the tests, [how to write a plugin](doc/developers/plugins.md) |

## What it is not

- Not a desktop environment. No full session manager (it only starts the
  programs of the autostart and asks the programs to close when you log out) and
  no desktop icons. The only programs are small ones for the settings, the
  fonts, the wallpaper and the screen lock.
- Not a compositor. No transparency, shadows or animations.
- Not a Wayland compositor and not planned to be one. X11 on Xorg only.
- Not themable to the last pixel. There are two looks, dark and light, each with
  a wallpaper of its own (a hazel tree by day and by night), and the panel and
  the dock can keep a look of their own in any theme (the bar of the dock can
  also be half height or missing, the icons are cut to their shape). They can
  be scaled and configured within reason.

## Quick start

```sh
sudo apt install build-essential pkg-config \
    libx11-dev libxft-dev libxrender-dev libxext-dev libxrandr-dev \
    libxinerama-dev libxcursor-dev libfontconfig-dev

make                      # build/tiny-shell and the other programs
tools/run-xephyr.sh       # try it in a nested X server, the safest way
sudo make install         # into /usr/local
```

Two more libraries are used when they are found, and `make LUA=no DBUS=no`
builds without them:

- Lua 5.3 or newer (`liblua5.4-dev`) runs the [plugins](doc/plugins.md).
- libdbus-1 (`libdbus-1-dev`) is for the status icons of modern applications,
  for videos that keep the display on and for logind.

To use it as your window manager, choose "Tiny Shell" on the login screen of a
display manager, or end your `~/.xinitrc` with `exec tiny-shell-session`. More is
in [Installation](doc/install.md#starting-a-session).

## Contributing

Please read [CONTRIBUTING.md](CONTRIBUTING.md), which lists the core decisions
of the project; the details are in the [developer documentation](doc/developers/index.md).

## License

tiny-shell is released under the [BSD 2-Clause License](LICENSE).
