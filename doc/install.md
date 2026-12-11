# Installation

How to build, install and try tiny-shell, and on which systems it runs.

## Platforms

| Platform | Status                                         |
| -------- | ---------------------------------------------- |
| Linux (glibc) | Primary target, with Xorg; built and tested in CI with GCC and Clang |
| Linux (musl)  | Alpine Linux, built and tested in CI |
| FreeBSD, OpenBSD, NetBSD | Built and tested in CI every week on a best effort basis |
| DragonFly BSD | Should work (X11 only), not tested |
| Wayland       | Not planned, X11 on Xorg only |

tiny-shell needs nothing from the system but the X libraries: no D-Bus, no
systemd, no GLib and no GPU features. Lua is used for the [plugins](plugins.md)
and libdbus-1 for what needs D-Bus when they are installed, and neither is
needed without them.

## Building

Requirements: a C++17 compiler, GNU make, `pkg-config` and the development files
of `x11`, `xft`, `xrender` and `xext`, and `xrandr` and `xinerama` for several
monitors (they are used when they are installed; `make RANDR=0 XINERAMA=0`
builds without them and the whole screen is one monitor), and `xcursor` for the
cursor theme (`libxcursor-dev`; `make XCURSOR=0` builds without it and the
pointer has the shapes of the X server).

```sh
sudo apt install build-essential pkg-config \
    libx11-dev libxft-dev libxrender-dev libxext-dev libxrandr-dev \
    libxinerama-dev libxcursor-dev libfontconfig-dev

make                 # build/tiny-shell, tiny-settings, tiny-fonts, tiny-about, tiny-wallpaper, tiny-lock
make release         # the same, small and stripped, into build-release/
make DEBUG=1         # into build-debug/, with the debugging information (-Og -g), much bigger,
                     # and with diagnostic messages on stderr (TINY_LOG)
```

`make deps` (`gmake deps` on the BSD systems) prints every library that the
build needs or can use: its version or `MISSING`, and what a build would do with
it (`BROKEN`, or `MISSING` with an older `pkg-config`, can also be a package
whose own requirements are missing, `pkg-config --print-errors --exists NAME`
says which). It builds nothing and does not stop at a missing library, so it
tells what to install. Give it the variables of your build (`make deps LUA=no`),
and `PKG_CONFIG_PATH` where the build needs it.

The names of the packages on other systems:

| System | Packages |
| ------ | -------- |
| Fedora | `gcc-c++ make pkgconf libX11-devel libXft-devel libXrender-devel libXext-devel libXrandr-devel libXinerama-devel libXcursor-devel fontconfig-devel` |
| Alpine | `build-base pkgconf libx11-dev libxft-dev libxrender-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev fontconfig-dev` |

On the BSD systems the program of GNU make is `gmake`:

| System | Packages and the build |
| ------ | ---------------------- |
| FreeBSD | `pkg install gmake pkgconf libX11 libXft libXrender libXext libXrandr libXinerama libXcursor fontconfig dejavu`, then `gmake PAM=no` |
| OpenBSD | X11 is a part of the base system; `pkg_add gmake`, then `PKG_CONFIG_PATH=/usr/X11R6/lib/pkgconfig gmake` |
| NetBSD | X11 is a part of the base system; `pkgin install gmake pkgconf`, then `PKG_CONFIG_PATH=/usr/X11R7/lib/pkgconfig gmake PAM=no` |

`PAM=no` is there because PAM refuses the password of an ordinary user on these
systems, see [Screen lock](lock.md#where-pam-is). To restart, shut down or
suspend the computer from the main menu a user needs rights, see
[Restart, shutdown and sleep](configuration.md#restart-shutdown-and-sleep).

Lua 5.3 or newer is optional too, and used by default when `pkg-config` finds it:
with `liblua5.4-dev` (Debian and Ubuntu), `lua-devel` (Fedora), `lua5.4-dev`
(Alpine), `lua54` (FreeBSD and `lang/lua54` of pkgsrc on NetBSD) or `lua-5.4`
(OpenBSD) installed, `make` builds the [plugins](plugins.md) of the panel
(`make LUA=no` does not, `make LUA=yes` insists on Lua). Without Lua the
shell is built without plugins and the build says so. The plugin code is about
80 kB of the program; Lua itself is a shared library of the system.

D-Bus is optional in the same way: with `libdbus-1-dev` (Debian and Ubuntu),
`dbus-devel` (Fedora), `dbus-dev` (Alpine), `dbus` (FreeBSD, OpenBSD, and
`sysutils/dbus` of pkgsrc on NetBSD) installed, `make` builds the shell with it
(`make DBUS=no` does not, `make DBUS=yes` insists on it). It is what the shell
needs for the [status icons of modern
applications](configuration.md#status-icons-of-applications) and for [videos
that keep the display on](configuration.md#videos-and-presentations) (the
session bus), and to work with
[logind](configuration.md#restart-shutdown-and-sleep) of systemd or elogind (the
system bus). Without it the build says so. At run time
no bus is needed.

PAM is optional: with `libpam0g-dev` (Debian and Ubuntu), `pam-devel` (Fedora) or
`linux-pam-dev` (Alpine) installed, `make` builds the screen lock with it
(`make PAM=no` does not, `make PAM=yes` insists on it). See [Screen lock](lock.md).

## Installation

```sh
sudo make install                 # into /usr/local
make install PREFIX=/usr DESTDIR=/tmp/stage   # a package: /tmp/stage/usr/...
sudo make uninstall               # the same PREFIX
```

It installs the programs into `bin/` and the contents of `data/` into `share/`.
No program gets a special mode: where the screen lock needs `tiny-lock-pwcheck`
to read the hash of the password (no PAM, or a BSD system), run `sudo make
install-setuid`, see [Screen lock](lock.md#tiny-lock-pwcheck-and-its-rights).
The caches of icons and desktop files (`gtk-update-icon-cache`,
`update-desktop-database`) are refreshed only when those tools are installed;
tiny-shell does not need them.
The files:

- `share/tiny-shell/icons/white` and `black`: the symbolic icons of the shell.
  The shell paints them with the color of the text, so it reads the `white`
  ones; the `black` ones are for other programs. The Icon Naming Specification
  names are used (`start-here` is the logo, `window-close`, `view-app-grid`,
  `application-x-executable` is the icon of an application that has none), and
  four names are the shell's own: `window`, `window-shade`, `window-switch` and
  `workspace-switcher`. Without the files the shell draws the symbols as before.
  `tools/icons/gen_icons.py` makes the set.
- `share/icons/hicolor/scalable/apps`: `tiny-shell`, `tiny-settings` and
  `tiny-fonts`, the icons of the windows of the programs.
- `share/applications`: the desktop files of `tiny-settings`, `tiny-fonts` and
  `tiny-about`, so that the launcher lists the first two and the dock finds the
  icons of their windows (`StartupWMClass`).
- `bin/tiny-shell-session`, the script that starts a session, and
  `share/xsessions/tiny-shell.desktop`, which puts "Tiny Shell" in the list of
  sessions of the display managers (see the section below).
- `share/tiny-shell/plugins`: the plugins that come with the shell (the battery,
  the network, the system monitor and the weather), see [Plugins](plugins.md).
- `share/backgrounds/tiny-shell`: the wallpapers, the hazel by day and the hazel
  by night (JPEG, 1920x1080), which are the defaults of the light and the dark
  style.

The files are searched in `$XDG_DATA_HOME`, `$XDG_DATA_DIRS` and
`/usr/local/share`. To try the shell from the build directory with the data from
the repository, run it with `XDG_DATA_DIRS=$PWD/data:/usr/share` and `build` in
the `PATH` (the script `tools/run-xephyr.sh` does it).

## Programs that are used at run time

None of them is needed to build or to start the shell. A missing one only takes
away what is in the second column.

| Program | What needs it |
| ------- | ------------- |
| `xterm`, or what `[commands] terminal` names | Terminal in the main menu, Super + T, applications with `Terminal=true` |
| `xkill` | Force Quit in the main menu |
| `setxkbmap` | the layouts of `[keyboard]` |
| `xrandr` | the position of the secondary monitor |
| `systemctl`, `shutdown`, `zzz` | restart, shutdown and sleep where logind does not do it, see [Configuration](configuration.md#restart-shutdown-and-sleep) |
| `dbus-run-session` | a session bus where the system has none |
| `unix_chkpwd` | checking the password of the screen lock on Linux without PAM, see [Screen lock](lock.md) |
| `curl` | the weather plugin |
| `pactl`, or `wpctl` with `pw-dump` and `pw-cli`, or `amixer` | the volume plugin on Linux |
| `mixer` (or `pactl`), `sndioctl`, `mixerctl` and `audiocfg` | the volume plugin on FreeBSD, OpenBSD and NetBSD |
| `busctl` or `dbus-send` (logind), or `brightnessctl` | changing the brightness on Linux (the brightness plugin reads it in `/sys`; `xbacklight` without a backlight there) |
| `backlight`, `wsconsctl`, `sysctl`, `xbacklight` | the brightness plugin on FreeBSD, OpenBSD and NetBSD (`xbacklight` where X has the backlight) |
| `nmcli` | the network plugin on Linux: connecting and the Wi-Fi networks |
| `ip`, `iw` | the network plugin on Linux without NetworkManager |
| `ifconfig`, `netstat` | the network and system monitor plugins on the BSD systems |
| `sysctl`, `apm`, `envstat`, `top`, `vmstat`, `swapctl`, `swapinfo` | the battery and system monitor plugins on the BSD systems (each uses those that it has) |
| `gtk-update-icon-cache` | `make install` refreshes the cache of the icons when it is there |
| `update-desktop-database` | `make install` refreshes the cache of the desktop files when it is there |

Where to get them. For the BSD systems a cell has the name of the package and, in
brackets, its place in the ports (pkgsrc on NetBSD). **base** is a part of the
system (on OpenBSD and NetBSD with the X sets), so there is nothing to install;
so are all the programs of the BSD plugins above (`pactl` on FreeBSD comes with
the package `pulseaudio`).

| Program | Debian and Ubuntu | FreeBSD | OpenBSD | NetBSD |
| ------- | ----------------- | ------- | ------- | ------ |
| `xterm` | `xterm` | `xterm` (`x11/xterm`) | base | base |
| `xkill` | `x11-utils` | `xkill` (`x11/xkill`) | base | base |
| `setxkbmap` | `x11-xkb-utils` | `setxkbmap` (`x11/setxkbmap`) | base | base |
| `xrandr` | `x11-xserver-utils` | `xrandr` (`x11/xrandr`) | base | base |
| `shutdown`, `zzz` | part of the system | base | base | base, no `zzz` |
| `dbus-run-session` | `dbus` | `dbus` (`devel/dbus`) | `dbus` (`x11/dbus`) | `dbus` (`sysutils/dbus`) |
| `curl` | `curl` | `curl` (`ftp/curl`) | `curl` (`net/curl`) | `curl` (`www/curl`) |
| `unix_chkpwd` | `libpam-modules-bin` | not used | not used | not used |
| `pactl` | `pulseaudio-utils` | `pulseaudio` (`audio/pulseaudio`), optional | not used | not used |
| `wpctl`, `pw-dump`, `pw-cli` | `wireplumber`, `pipewire-bin` | not used | not used | not used |
| `amixer` | `alsa-utils` | not used | not used | not used |
| `busctl`, `dbus-send` | `systemd`, `dbus-bin` | not used | not used | not used |
| `brightnessctl` | `brightnessctl`, optional | not used | not used | not used |
| `xbacklight` | `xbacklight`, or `acpilight` | `xbacklight` (`x11/xbacklight`), optional | base | `xbacklight` (`x11/xbacklight`), optional |
| `nmcli` | `network-manager` | not used | not used | not used |
| `ip`, `iw` | `iproute2`, `iw` | not used | not used | not used |
| `gtk-update-icon-cache` | `libgtk-3-bin` | `gtk-update-icon-cache` (`graphics/gtk-update-icon-cache`) | `gtk4-update-icon-cache` (`x11/gtk+4,-guic`) | `gtk3+` (`x11/gtk3`) |
| `update-desktop-database` | `desktop-file-utils` | `desktop-file-utils` (`devel/desktop-file-utils`) | `desktop-file-utils` (`devel/desktop-file-utils`) | `desktop-file-utils` (`sysutils/desktop-file-utils`) |

## Trying it

The safest way is a nested X server. The script builds the window manager and
starts it in `Xephyr` with a session from `local/xinitrc`, which it creates from
[examples/xinitrc](https://github.com/ondratu/tiny-shell/blob/master/examples/xinitrc) on the first run (`local/` is not in git,
so you can change it freely; see the script for `local/env.sh`):

```sh
tools/run-xephyr.sh
```

To use tiny-shell as your real window manager, see
[the session section below](#starting-a-session). Set `scale` in the section `[display]` (for example `1.5` or `2`) of the
configuration file to scale the theme on a high-DPI screen.

## Starting a session

**A display manager** (GDM, LightDM, SDDM, XDM...) lists "Tiny Shell" among the
sessions after `make install` (the file `share/xsessions/tiny-shell.desktop`).
Choose it on the login screen. Some display managers read the list only when
they start, so restart one that does not show it. A display manager that does
not look in `PREFIX/share/xsessions` needs the file in `/usr/share/xsessions`
(install with `PREFIX=/usr`).

**startx or xinit:** end `~/.xinitrc` with

```sh
exec tiny-shell-session
```

Both ways run the script `tiny-shell-session`, which

- sets `XDG_CURRENT_DESKTOP=tiny-shell` (unless the display manager did),
- adds `~/.local/bin` to `PATH` and the usual directories to `XDG_DATA_DIRS`, so
  the launcher finds the programs and applications that you installed,
- reads [`~/.config/tiny-shell/environment`](session.md#the-environment-file),
- starts a D-Bus session bus when the system has none and `dbus-run-session` is
  installed, and
- starts `tiny-shell`; the session ends when it does.

Arguments of the script are passed to `tiny-shell`.
