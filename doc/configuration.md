# Configuration

Most settings can be changed in [`tiny-settings`](applications.md#settings);
this page describes the file that it writes.

## The configuration file

The settings are in `tiny-shell.ini`: the global one in `$XDG_CONFIG_DIRS`
(`/etc/xdg`; `/usr/local/etc/xdg` on the BSDs) and the one of the user in
`$XDG_CONFIG_HOME` (`~/.config`), whose keys win. Both are optional;
`tiny-shell --info` shows the files and the settings in use. A wrong value is
reported on stderr and the default is used.

The shell reads the file again after `tiny-shell --reload`; the scale and the
font of the shell need a restart. When `tiny-settings` or the dock writes the
file of the user, **comments are lost**.

All the keys, with their defaults or an example:

```ini
[theme]
# The font of the shell: a family, or a list for missing characters
font = DejaVu Sans,sans
# The size in points (4 to 96) and the style ("Bold", "Italic"; empty: regular)
font_size = 12
font_style =
# dark, light, or auto: light from light_from until light_to
style = dark
light_from = 07:00
light_to = 19:00
# Tell GTK and Qt programs the theme, the font and the DPI
xsettings = yes
# The GTK 3 themes (directories in themes/) of the light and the dark style
gtk_theme = Adwaita
gtk_theme_dark = Adwaita-dark
# The theme and the size of the mouse pointer; empty and 0 leave the system's
cursor_theme = Adwaita
cursor_size = 32

[xft]
# How the programs draw text; empty: the system decides
# antialias: yes or no; hinting: none, slight, medium or full;
# rgba: none, rgb, bgr, vrgb or vbgr
antialias = yes
hinting = slight
rgba = rgb

[wallpaper]
# A PNG or JPEG file; no key: the wallpaper of the style; empty: none
file = ~/Pictures/mountains.jpg
# fill, center or tile
mode = fill

[commands]
# The defaults depend on the system, see Restart, shutdown and sleep
reboot = systemctl reboot
poweroff = systemctl poweroff
suspend = systemctl suspend
hibernate = systemctl hibernate
# The terminal; applications with Terminal=true get the command after it
terminal = xterm -e
lock = tiny-lock

[launcher]
# auto (follows [theme] style), light or dark
style = auto

[lock]
style = auto
# Minutes from the display off to the lock: 0, 1, 2, 5, 10, 30 or never
delay = never
# Lock before a sleep that the menu did not start (needs logind)
before_sleep = yes
# How the password is checked: auto, pam, checker or pwcheck
auth = auto
pam_service = tiny-lock

[display]
# The scale of everything, 1 to 16 (needs a restart)
scale = 1.5
# Minutes without input to switch the display off: 5, 10, 15, 30, 60 or
# never; no key: what the X server has
off_after = 15
# no: switch the display off only by a black window (for broken drivers)
dpms = yes

[session]
# Start the autostart programs, see The session
autostart = yes
# Ask before the logout, the restart and the shutdown
confirm = no

[keyboard]
# Up to four layouts of setxkbmap, a variant for each, and the options;
# no layout: the keyboard stays as the system has it
layout = cz,us
variant =
options = grp:caps_toggle
# Show the layout in the panel
indicator = no

[panel]
# A strftime() format; empty: no clock
clock_format = %A %e %B %R
# center, left or right
clock_position = center
# monday or sunday: the first column of the calendar
week_start = monday
# auto (the count when there are notifications), always or never
notifications = auto
style = auto
# The Applications button
applications_menu = yes
system_tray = yes

[desktop]
# The top left corner of the screen: off or show-desktop
hot_corner = off

[monitors]
# The monitor of the shell: auto (the primary one), a number from the left or
# an output name (DP-1)
primary = auto
secondary = auto
# Where the secondary monitor is: keep, right, left, above or below
placement = keep

[dock]
style = auto
# full, half or none
bar = full
# autohide, on or off
mode = autohide
# What a click on the icon of the application that has the focus does:
# minimize (hides its window, when it has one) or focus
click_active = minimize
# An icon in the dock that hides all the windows and brings them back
show_desktop = no
# The ids of the desktop files of the favorites
favorites = firefox.desktop;org.gnome.Nautilus.desktop
```

[examples/tiny-shell.ini](https://github.com/ondratu/tiny-shell/blob/master/examples/tiny-shell.ini)
is a file to start with.

## Restart, shutdown and sleep

Where logind runs (systemd or elogind), it restarts, shuts down and puts the
computer to sleep, and nothing has to be set; it may ask for a password through
the polkit agent of your session. A command in `[commands]` always wins over
logind.

Without logind the defaults are:

| System | `reboot`, `poweroff` | `suspend` | `hibernate` |
| ------ | -------------------- | --------- | ----------- |
| Linux with systemd | `systemctl reboot`, `systemctl poweroff` | `systemctl suspend` | `systemctl hibernate` |
| FreeBSD | `/sbin/shutdown -r now`, `/sbin/shutdown -p now` | `/usr/sbin/zzz` | none |
| OpenBSD | the same | `/usr/sbin/zzz` | `/usr/sbin/ZZZ` |
| NetBSD, DragonFly | the same | none | none |

- **FreeBSD, NetBSD:** the user must be in the group `operator`
  (`pw groupmod operator -m anna`, `usermod -G operator anna`).
- **OpenBSD:** the group `_shutdown`; sleep needs `apmd` running.
- **NetBSD:** only root can suspend, set for example
  `suspend = sudo -n /sbin/sysctl -w hw.acpi.sleep.state=3`.
- **Linux without systemd and elogind:** set the commands yourself, for example
  `reboot = doas reboot`.

Suspend and Hibernate are in the menu only when they can work; an empty value
(`suspend =`) hides them. The screen is locked before the computer goes to
sleep, also when the sleep comes from a closed lid or a key (with logind).

## The lock

`[commands] lock` is run by Super + L and Lock Screen; `tiny-lock` is the
default, and another locker (`slock`, `i3lock -n`) can be set. The `[lock]`
keys are described in [Screen lock](lock.md).

## The power saving of the display

`[display] off_after` switches the display off after the given minutes without
input. Without the key the shell leaves what the X server has (`xset dpms`).
A video player or a browser that plays a video keeps the display on (with
D-Bus, or by `xdg-screensaver`); locking by hand still works.

## The keyboard

```ini
[keyboard]
layout = cz,us
variant = ,intl
options = grp:caps_toggle
indicator = yes
```

The layouts and variants have the names of `setxkbmap` (see
`/usr/share/X11/xkb/rules/evdev.lst`), which must be installed. Without
`layout` the keyboard stays as the system has it (on
[NomadBSD](https://nomadbsd.org/) leave it so). `indicator = yes` shows the
layout in the panel; a click on it switches the layout. Alt+Shift as the switch
key clashes with Alt+Shift+Tab; Caps Lock or Win+Space is better.

## The clock

`[panel] clock_format` is a format of `strftime()`; the names of the days and
the months follow the language of the session (`LANG`). The default `%A %e %B
%R` shows `Thursday 5 November 15:33`. An empty format hides the clock.

`[panel] clock_position` is `center` (the default), `left` (after the
Applications button) or `right` (at the edge of the screen).

A click on the clock opens a dialog with the calendar at the right: the name
and the date of today, the month with arrows to the previous and the next one,
and the days in the columns of the week, today marked. The
[notifications](usage.md#notifications-of-programs) are at its left.
`[panel] week_start` is `monday` (the default) or `sunday`; `tiny-settings` has
it as "Week starts".

`[panel] notifications` says when the count of the notifications is in the
panel, beside the clock: `auto` (the default) when there is a notification,
`always` or `never`; `tiny-settings` has it as "Notifications". The dialog
opens from the clock in any case. "Do Not Disturb" is kept in
`~/.local/state/tiny-shell/state.ini` (`$XDG_STATE_HOME`).

## The order of the plugins

`[panel] order` is a list of ids of plugins, the one nearest to the right edge
first, for example `order = volume;battery;weather`; `tiny-settings` writes it
when a plugin is switched. Plugins that are not listed follow: battery, volume,
network, bluetooth, brightness and theme in this order, then the others by their ids. The
status icons stay together whatever the order says.

## Settings for GTK and Qt (XSETTINGS)

The shell tells programs the dark or the light theme, the font, the scale, the
mouse pointer and the `[xft]` settings. A settings daemon that already runs
(`xsettingsd`, `gsd-xsettings`) is left alone, and `[theme] xsettings = no`
turns it off. The theme follows the toolkit of the program:

| Program | Follows | How |
|---|---|---|
| GTK 3 and GTK 4 without libadwaita | the GTK theme | `gtk_theme` and `gtk_theme_dark`, installed in `themes/` |
| libadwaita (GTK 4) | dark or light | at once, the shell answers `color-scheme` of the desktop portal |
| Qt 6 | the GTK theme | `QT_QPA_PLATFORMTHEME=gtk3` (Debian: `qt6-gtk-platformtheme`), at once |
| Qt 6 | dark or light | `QT_QPA_PLATFORMTHEME=xdgdesktopportal` (Debian: `qt6-xdgdesktopportal-platformtheme`), programs that start later |
| Qt 5 | does not follow | |

`gtk_theme` and `gtk_theme_dark` are the names of directories in `themes/`
(`/usr/share/themes`, `~/.themes`) and `tiny-settings` lists them. Without a
theme of that name a GTK 3 program stays light, so install the theme
(`Adwaita-dark` is in `gnome-themes-extra`, [adw-gtk3](https://github.com/lassekongo83/adw-gtk3)
has `adw-gtk3` and `adw-gtk3-dark`) or set the names of another pair. The shell
answers the portal itself where `xdg-desktop-portal` is not installed. The
platform themes of Qt are described in
[QStyleHints::colorScheme](https://doc.qt.io/qt-6/qstylehints.html#colorScheme-prop)
and [QGuiApplication](https://doc.qt.io/qt-6/qguiapplication.html).

The mouse pointer theme (`[theme] cursor_theme` and `cursor_size`) needs a
build with libXcursor.

## The system tray

The panel shows the icons of programs (the old XEMBED tray protocol), left of
the plugins. `[panel] system_tray = no` turns the tray off, for example when
another tray (`stalonetray`) runs.

### Status icons of applications

In a build with [D-Bus](install.md#building), the panel also shows the status
icons of modern applications (StatusNotifierItem: Qt, Electron, messengers).
A left click activates the application, the right click opens its menu, the
middle button and the wheel do what the application says.

## Wallpaper

Without `[wallpaper] file` the wallpaper follows the style: a hazel tree by day
in the light style, by night in the dark one. `file` takes a PNG or JPEG
(the path absolute or starting with `~/`) and `mode` says how it is drawn:

- **fill** (the default): scaled to cover the screen, the rest cut;
- **center**: not scaled, in the middle;
- **tile**: not scaled, repeated.

The picture can be set from a shell too: `tiny-wallpaper [-m MODE] [FILE]`.

## Multiple monitors

The panel, the dock, the launcher and the switcher are on the primary monitor
(`[monitors] primary`). A new window opens on the monitor with the pointer, and
maximized and fullscreen windows fill their own monitor. `placement` puts the
secondary monitor to the right, left, above or below the primary one (with
`xrandr`). In `tiny-settings`, the section Displays shows the number of each
monitor on it. A monitor plugged in or out is used at once.

## Where the launcher looks for applications

The launcher, the menu and the dock read the `.desktop` files from
`applications/` in `$XDG_DATA_HOME` (`~/.local/share`), then in
`$XDG_DATA_DIRS` (`/usr/local/share:/usr/share`) and in `/usr/local/share`.
Other prefixes (`/usr/pkg/share` on NetBSD) belong to `XDG_DATA_DIRS` in
`~/.config/tiny-shell/environment` (see [The session](session.md)). Hidden
applications (`NoDisplay`, `OnlyShowIn` of another desktop) are not listed.

Programs are started with the `PATH` of the shell, so add `~/.local/bin` there.

## Plugins

Each plugin has a section `[plugin.<id>]` with `enabled = yes` or `no` and its
own settings, described in [Plugins](plugins.md). `tiny-settings` writes them.

```ini
[plugin.weather]
enabled = yes
location = Prague
units = imperial
```

## Command line

```
tiny-shell [--replace] [--info] [--reload] [--version] [--help]
```

- `--replace` takes over from a running window manager.
- `--info` prints the version and the settings in use.
- `--reload` makes the running shell read the configuration again (like
  `kill -HUP`).
