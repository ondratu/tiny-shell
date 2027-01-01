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

tiny-shell needs only the X libraries; no systemd, no GLib, no GPU. Lua (for
the plugins), D-Bus and PAM are optional.

## Building

Requirements: a C++17 compiler, GNU make, `pkg-config` and the development files
of `x11`, `xft`, `xrender` and `xext`; `xrandr`, `xinerama` (several monitors)
and `xcursor` (the pointer theme) are used when they are installed.

```sh
sudo apt install build-essential pkg-config \
    libx11-dev libxft-dev libxrender-dev libxext-dev libxrandr-dev \
    libxinerama-dev libxcursor-dev libfontconfig-dev

make                 # build/tiny-shell, tiny-settings, tiny-fonts, tiny-about, tiny-wallpaper, tiny-lock
make release         # the same, small and stripped, into build-release/
make DEBUG=1         # into build-debug/, with debugging information and messages
```

`make deps` (`gmake deps` on the BSD systems) lists the libraries that the
build needs or can use, and which of them are missing.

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

`PAM=no` is there because PAM can't check the password of an ordinary user on
these systems, see [Screen lock](lock.md#how-the-password-is-checked).

The optional libraries are used when they are found; `=no` builds without them,
`=yes` fails when they are missing:

| Variable | Debian, Ubuntu | Fedora | Alpine | BSD | What it adds |
| -------- | -------------- | ------ | ------ | --- | ------------ |
| `LUA` | `liblua5.4-dev` | `lua-devel` | `lua5.4-dev` | `lua54`, `lua-5.4` | the [plugins](plugins.md) |
| `DBUS` | `libdbus-1-dev` | `dbus-devel` | `dbus-dev` | `dbus` | [status icons](configuration.md#status-icons-of-applications), videos that keep the display on, [logind](configuration.md#restart-shutdown-and-sleep) |
| `PAM` | `libpam0g-dev` | `pam-devel` | `linux-pam-dev` | (use `PAM=no`) | the password of the [screen lock](lock.md) through PAM |

## Installation

```sh
sudo make install                 # into /usr/local
make install PREFIX=/usr DESTDIR=/tmp/stage   # a package: /tmp/stage/usr/...
sudo make uninstall               # the same PREFIX (and MANDIR)
```

It installs the programs, their manual pages, the icons, the desktop files, the
plugins, the wallpapers and the session for display managers. The manual pages
go to `MANDIR` (`PREFIX/share/man`); where `man` does not look there, as it may
be on OpenBSD, set it, for example `make install MANDIR=/usr/local/man`. Where the screen lock needs
`tiny-lock-pwcheck` (no PAM, the BSD systems), run also
`sudo make install-setuid`, see [Screen lock](lock.md#how-the-password-is-checked).

## Programs that are used at run time

None of them is needed to start the shell; a missing one takes away only what
the second column says.

| Program | What needs it |
| ------- | ------------- |
| `xterm`, or what `[commands] terminal` names | Terminal in the main menu, Super + T, applications with `Terminal=true` |
| `xkill` | Force Quit in the main menu |
| `xdg-mime` (xdg-utils) | the default programs for folders, web pages and pictures in tiny-settings |
| `setxkbmap` | the layouts of `[keyboard]` |
| `xrandr` | the position of the secondary monitor |
| `systemctl`, `shutdown`, `zzz` | restart, shutdown and sleep where logind does not do it, see [Configuration](configuration.md#restart-shutdown-and-sleep) |
| `dbus-run-session` | a session bus where the system has none |
| `xdg-desktop-portal` | optional, the shell answers the questions of programs about the dark or light theme without it, see [Configuration](configuration.md#settings-for-gtk-and-qt-xsettings) |
| `unix_chkpwd` | checking the password of the screen lock on Linux without PAM, see [Screen lock](lock.md) |
| `curl` | the weather plugin |
| `pactl`, or `wpctl` with `pw-dump` and `pw-cli` (and `pw-mon`), or `amixer` (and `alsactl`) | the volume plugin on Linux; the ones in brackets show changes made elsewhere at once |
| `mixer` (or `pactl`), `sndioctl`, `mixerctl` and `audiocfg` | the volume plugin on FreeBSD, OpenBSD and NetBSD |
| `busctl` or `dbus-send` (logind), or `brightnessctl` | the brightness plugin on Linux |
| `backlight`, `wsconsctl`, `sysctl`, `xbacklight` | the brightness plugin on FreeBSD, OpenBSD and NetBSD |
| `nmcli` | the network plugin on Linux: connecting and the Wi-Fi networks |
| `ip`, `iw` | the network plugin on Linux without NetworkManager |
| `ifconfig`, `netstat` | the network and system monitor plugins on the BSD systems |
| `bluetoothctl` | the bluetooth plugin (BlueZ, Linux) when there is no D-Bus; with it BlueZ is asked directly |
| `udisksd` (UDisks2) | the removable media plugin (Linux), over D-Bus; nothing is shown without it |
| `xdg-open` | the removable media plugin opens the folder of a mounted volume with it |
| `sysctl`, `apm`, `envstat`, `top`, `vmstat`, `swapctl`, `swapinfo` | the battery and system monitor plugins on the BSD systems (each uses those that it has) |
| `gtk-update-icon-cache` | `make install` refreshes the cache of the icons when it is there |
| `update-desktop-database` | `make install` refreshes the cache of the desktop files when it is there |

The packages; for the BSD systems with their place in the ports (pkgsrc on
NetBSD). **base** is a part of the system, as are the programs of the BSD
plugins.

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
| `bluetoothctl` | `bluez` | not used | not used | not used |
| `udisksd` | `udisks2` | not used | not used | not used |
| `gtk-update-icon-cache` | `libgtk-3-bin` | `gtk-update-icon-cache` (`graphics/gtk-update-icon-cache`) | `gtk4-update-icon-cache` (`x11/gtk+4,-guic`) | `gtk3+` (`x11/gtk3`) |
| `update-desktop-database` | `desktop-file-utils` | `desktop-file-utils` (`devel/desktop-file-utils`) | `desktop-file-utils` (`devel/desktop-file-utils`) | `desktop-file-utils` (`sysutils/desktop-file-utils`) |

## Trying it

Try it in a nested X server first, from the source tree:

```sh
tools/run-xephyr.sh
```

The session is in `local/xinitrc`, made from
[examples/xinitrc](https://github.com/ondratu/tiny-shell/blob/master/examples/xinitrc)
on the first run. On a high-DPI screen set `[display] scale` (`1.5`, `2`).

## Starting a session

**A display manager** (GDM, LightDM, SDDM...) lists "Tiny Shell" among the
sessions after `make install`. A display manager that does not look in
`PREFIX/share/xsessions` needs `PREFIX=/usr`.

**startx or xinit:** end `~/.xinitrc` with

```sh
exec tiny-shell-session
```

Both run `tiny-shell-session`, which sets `XDG_CURRENT_DESKTOP`, adds
`~/.local/bin` to `PATH`, reads
[`~/.config/tiny-shell/environment`](session.md#the-environment-file), starts a
D-Bus session bus when there is none, and starts `tiny-shell`.
