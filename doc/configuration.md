# Configuration

Everything that can be set, and what to do to set it.

## The configuration file

The settings are in an ini file, `tiny-shell.ini`, read from two places and
layered: the global one in `$XDG_CONFIG_DIRS` (`/etc/xdg` by default; set the
variable to `/usr/local/etc/xdg` where the system keeps its files there, e.g. on
the BSDs) and then the one of the user in `$XDG_CONFIG_HOME` (`~/.config` by
default). A key of the user's file replaces the same key of the global file, so
it only needs the keys that differ. Both files are optional, `tiny-shell --info`
lists them and the settings in use. The file is read when tiny-shell starts and
again when it gets `SIGHUP` or is run as `tiny-shell --reload` (see [the command line](#command-line)); a
line or a value that is wrong is reported on stderr and the default is used.

```ini
# A comment is a whole line that starts with # or ; (not the end of a line)
[theme]
# The font of the shell: a family (see tiny-fonts for the names) or a list of
# them, separated by commas; the next ones are used for the characters that the
# first one does not have, and when it is not installed
font = DejaVu Sans,sans
# The size in points at the scale 1, from 4 to 96
font_size = 12
# The colors of everything the shell draws, the title bars of the windows
# included: dark (the default), light, or auto, which is light from light_from
# until light_to and dark the rest of the day. The panel, the dock, the launcher
# and the lock screen can differ, see [panel], [dock], [launcher] and [lock]
# style
style = dark
# With style = auto: the time of day that the light style begins and the dark
# one begins (24 hours, "7:30" or "07:30"); light_to may be earlier than
# light_from (the light style goes over midnight), but not the same
light_from = 07:00
light_to = 19:00
# The style of the font, a name that the family has ("Bold", "Italic"); empty
# is the default style. The title bars are always bold.
font_style = Bold
# Tell GTK and Qt programs the theme, the font and the DPI (XSETTINGS, see
# below): yes (the default) or no
xsettings = yes
# The theme of the mouse pointer (a directory of ~/.icons or of icons/ in
# the data directories, like "Adwaita") and its size in pixels, 0 to 256.
# Empty and 0 leave what the system says. Needs libXcursor.
cursor_theme = Adwaita
cursor_size = 32

[xft]
# How the programs draw text, put into the X resources Xft.* when tiny-shell
# starts (Xft.dpi comes from [display] scale). Empty (or no key) means "not set":
# the system decides.
# yes or no
antialias = yes
# none, slight, medium or full
hinting = slight
# The order of the subpixels of the display: none, rgb, bgr, vrgb or vbgr
rgba = rgb

[wallpaper]
# A PNG or JPEG file; empty is no wallpaper, no key is the wallpaper of the
# style (see Wallpaper below). ~/ is the home.
file = ~/Pictures/mountains.jpg
# fill (the default), center or tile
mode = fill

[commands]
# Restart, Shutdown, Suspend and Hibernate in the main menu; the defaults
# depend on the system, see Restart, shutdown and sleep below
reboot = systemctl reboot
poweroff = systemctl poweroff
suspend = systemctl suspend
hibernate = systemctl hibernate
# Runs the applications with Terminal=true, the command follows it; the
# Terminal item of the main menu and Super + T start the program alone (xterm)
terminal = xterm -e
# Super + L and the Lock Screen item of the main menu; see The lock below
lock = tiny-lock

[launcher]
# The colors of the launcher: auto (follows [theme] style),
# light or dark whatever the theme is
style = auto

[lock]
# The colors of the lock screen: auto (follows [theme] style), light or dark
# whatever the theme is
style = auto
# Minutes from the moment the display goes off ([display] off_after) to the lock:
# 0 (at once), 1, 2, 5, 10, 30 or never (the default)
delay = never
# How tiny-lock-auth checks the password: auto (the default), pam, checker or
# pwcheck
auth = auto
# The PAM service; a service with no file in /etc/pam.d uses "other"
pam_service = tiny-lock

[display]
# The scale of everything on the screen: a number above 0, up to 16;
# tiny-settings offers 100 %, 125 %, 150 %, 200 % and 250 % (1, 1.25, 1.5, 2
# and 2.5). The X resource Xft.dpi is set to 96 dpi times it, for the programs
# that read the DPI. It is used after a restart of the shell
scale = 1.5
# Minutes without input to switch the display off: 5, 10, 15, 30, 60 or never;
# without the key the X server keeps what it has (see xset)
off_after = 15
# yes (the default): the shell sets the time of DPMS in the X server as well;
# no: DPMS is left alone and only the black window of the shell turns the
# display off (for drivers where DPMS does nothing or hangs)
dpms = yes

[session]
# Start the programs of ~/.config/autostart and /etc/xdg/autostart with the
# session (see the Session page): yes (the default) or no
autostart = yes
# Ask before the logout, the restart and the shutdown (a dialog with a countdown
# of a minute): yes or no (the default). The programs are asked to close either way.
confirm = no

[keyboard]
# The layouts of the keyboard (names of setxkbmap), up to four, with a variant
# for each (empty for the default one) and the options, e.g. the keys that
# switch the layout; without layout the keyboard stays as the system has it
layout = cz,us
variant =
options = grp:caps_toggle
# Show the layout in use (cz) in the panel, next to the clock: yes or no (the
# default). A click opens a menu of the layouts when there are more than one.
indicator = no

[panel]
# The clock at the right end of the panel: a format of strftime(); empty is
# no clock. The names of the days and the order of the date follow LC_TIME / LANG.
# It changes at the start of every minute (the default is below)
clock_format = %A %e %B %R

# The colors of the panel and of its main menu: auto (the default: follow
# [theme] style), light or dark whatever the theme is
style = auto

# The button Applications next to the main menu: a menu of the installed
# applications in groups by their categories. yes (the default) or no
applications_menu = yes

# The icons of programs (the system tray) in the panel, left of the clock:
# yes (the default) or no. Set no when another tray (stalonetray, trayer) runs.
system_tray = yes

[desktop]
# What the pointer in the top left corner of the screen (the monitor of the
# panel) does: off (the default) or show-desktop, which minimizes the windows,
# and again brings them back, like Super + D
hot_corner = off

[monitors]
# The monitors are numbered from the left (and from the top when they start at
# the same place). The monitor of the panel, the dock, the launcher and the
# dialogs: auto (the primary monitor of RandR), a number, or the name of an
# output (DP-1)
primary = auto
# The monitor that placement moves: auto (the first one that is not the
# primary), a number or the name of an output
secondary = auto
# Where the secondary monitor is, seen from the primary one: keep (as the
# system has it), right, left, above or below. It runs xrandr.
placement = keep

[dock]
# The colors of the dock and of its menus, the Alt + Tab switcher too: auto
# (the default: follow [theme] style), light or dark whatever the theme is
style = auto
# The bar under the icons: full (the default), half (a half of the dock high,
# the icons stick out above it) or none (only the icons). The windows and the
# desktop show between and around the icons
bar = full
# When the dock is shown: autohide (the default: it is hidden while the active
# window covers it, and the pointer resting at the bottom edge of the screen
# shows it until the pointer has left the dock), on (always) or off (never)
mode = autohide
# Applications that stay in the dock when they do not run: the ids of their
# desktop files, separated by ;. The menu of the dock writes it (see [Using the shell](usage.md#the-dock-and-the-favorite-applications))
favorites = firefox.desktop;org.gnome.Nautilus.desktop
```

[examples/tiny-shell.ini](https://github.com/ondratu/tiny-shell/blob/master/examples/tiny-shell.ini) is a file to start with.

### Restart, shutdown and sleep

Where logind runs (systemd or elogind, and a build with
[D-Bus](install.md#building)), it restarts, shuts down, suspends and hibernates
the computer: nothing has to be set. **A command that you write in `[commands]`
wins** over logind, also when it is the same as the default. logind says what
you may do (it is asked again whenever the menu is opened): Suspend and
Hibernate are in the menu when it can do them for you, and where it wants a
password it asks the polkit agent of your session (tiny-shell has none of its
own, so without one it refuses and a dialog says why). A restart or a shutdown
that logind does not allow is left to the command. The commands are also in
`tiny-settings` (Commands, **Edit…**, in the section Power).

Without logind and without the keys the commands of `[commands]` are these,
chosen when tiny-shell is built:

| System | `reboot`, `poweroff` | `suspend` | `hibernate` |
| ------ | -------------------- | --------- | ----------- |
| Linux with systemd | `systemctl reboot`, `systemctl poweroff` | `systemctl suspend` | `systemctl hibernate` |
| FreeBSD | `/sbin/shutdown -r now`, `/sbin/shutdown -p now` | `/usr/sbin/zzz` | none |
| OpenBSD | the same | `/usr/sbin/zzz` | `/usr/sbin/ZZZ` |
| NetBSD, DragonFly | the same | none | none |

- On **FreeBSD** and **NetBSD** the user has to be in the group `operator` to run
  `shutdown` (and on FreeBSD to suspend): `pw groupmod operator -m anna` on
  FreeBSD, `usermod -G operator anna` on NetBSD; log in again then.
- On **OpenBSD** the group of `shutdown` is `_shutdown` (`usermod -G _shutdown
  anna`). `zzz` and `ZZZ` ask `apmd` (`rcctl enable apmd && rcctl start apmd`),
  whose socket the group `wheel` may use.
- On **NetBSD** only root may put the computer to sleep, so there is no default;
  with a rule of `sudo` or `doas` for it set for example
  `suspend = sudo -n /sbin/sysctl -w hw.acpi.sleep.state=3`.
- On **Linux without systemd and without elogind** set `reboot` and `poweroff`
  (for example `doas reboot`), and `suspend` and `hibernate` if you want the
  items.

**Suspend** and **Hibernate** are in the main menu only when they have a command;
an empty value (`suspend =`) takes the item off. On Linux the defaults are there
only when the kernel offers the state (`/sys/power/state`). The screen is locked
first (`[commands] lock`) and the command runs when the lock has covered the
screen for 3 seconds, or after a lock command that only asks another program to
lock and ends with success at once. If the screen can't be locked (for example
while another program holds the keyboard), or you unlock it in the meantime, the
computer is not put to sleep and a dialog says so.

A sleep that the shell did not start (a closed lid, the sleep key, another
program) locks the screen too where logind runs: the shell asks logind to wait
for it, which it does for a few seconds only (`InhibitDelayMaxSec` of
`logind.conf`, 5 s by default). `[lock] before_sleep = no` (Sleep lock in the
section Security of `tiny-settings`) leaves it out, for
example when `xss-lock` does it already. Without logind a closed lid does not
lock the screen.

If the program of a command is given with its path and you may not run it, the
dialog says so before any window is asked to close.

tiny-shell writes the file of the user (never the global one) when you change
the favorites of the dock, and so does `tiny-settings` (see [Applications](applications.md#settings)). It makes the
whole file again from the values that were in it, so **your comments are lost**
and the sections come in the order of their names; the values of the global file
are not copied into it. The new file replaces the old one in one step, and a
failure is reported on stderr and leaves the old file as it was. The file says
so at the top.

## The lock

`[commands] lock` is the command that Super + L and the Lock Screen item run;
the default is `tiny-lock`, the screen lock of tiny-shell
(see [Screen lock](lock.md)). Another locker (`slock`, `i3lock`) can be set
here.

`[lock]` is read by `tiny-lock`:

| Key | Value | What it says |
| --- | ----- | ------------ |
| `style` | `auto`, `light`, `dark` | the colors of the lock screen; `auto` follows `[theme] style`, the others stay the same in any theme (a black lock over the light theme, or a light one over the dark theme) |
| `before_sleep` | `yes`, `no` | lock the screen before a sleep that the main menu did not start; `yes` is the default, it needs logind (see [Restart, shutdown and sleep](#restart-shutdown-and-sleep)) |
| `delay` | `0`, `1`, `2`, `5`, `10`, `30`, `never` | minutes from the moment the display is switched off (`[display] off_after`) to the lock; `0` locks at once, `never` is the default (see [the order of the display and the lock](lock.md#when-the-screen-goes-off-and-is-locked)) |
| `auth` | `auto`, `pam`, `checker`, `pwcheck` | how the password is checked; `auto` takes PAM where it can work, then `unix_chkpwd`, then `tiny-lock-pwcheck` |
| `pam_service` | a name | the PAM service, `tiny-lock` by default; no file is needed for it |
| `checker` | a path | the program like `unix_chkpwd`, when it is not where the system keeps it |
| `pwcheck` | a path | `tiny-lock-pwcheck`, when it is not next to `tiny-lock` |

A wrong value is reported on stderr and the default is kept. A change is read
the next time the screen is locked; `delay` is read by tiny-shell itself, so it
needs a restart or `tiny-shell --reload`.

## The power saving of the display

`[display] off_after` switches the display off after the given minutes without
input: 5, 10, 15, 30, 60, or `never`, which keeps it on. Without the key tiny-shell
does not touch the setting of the X server, so what `xset dpms` or the
configuration of Xorg says stays. If the key is taken out (or Unchanged is
chosen in `tiny-settings`) and the settings are read again, the shell puts back
what the X server had before it changed it.

The display goes off in two ways, both after the same time:

1. **By software.** The shell covers the screen with a black window and takes
   the pointer away. The first key or move of the pointer, in any program,
   uncovers it (the shell looks at the idle time of the X server, so it wakes
   once in the limit and then often only while the screen is black). A key
   that wakes the screen still goes to the program that has the focus. This
   works on every X server, also where the display can't really be switched
   off (a virtual machine).
2. **By DPMS.** The X server switches the display off itself (the extension
   is in libXext, which is linked anyway). An X server without it (Xvfb,
   Xephyr, some remote servers) gets one message and nothing else changes.

The same setting is Display off in the section Power of `tiny-settings`, and
the lock after it is Lock after in the section Security. The shell sets it
when it starts and when it is told to read the settings again
(`tiny-shell --reload`).

`[display] dpms = no` (DPMS in the section Power) leaves DPMS alone: the shell
does not set its time and the display goes off only by the black window. It is
for the drivers that say they have DPMS and do nothing (the VESA driver in a
virtual machine), or that hang the computer with it. The default is `yes`.

The lock itself follows the display: `[lock] delay` counts from the moment the
display goes off, and a lock that comes after it stays dark until the next
input (see [the lock](lock.md)).

### Videos and presentations

Watching a film needs no key and no pointer, so a program that plays one can ask
to keep the display on. tiny-shell answers both common ways:

- **`org.freedesktop.ScreenSaver`** on the D-Bus session bus (`Inhibit` and
  `UnInhibit` of the [Idle Inhibition
  Service](https://specifications.freedesktop.org/idle-inhibit/latest/)), which
  web browsers and many video players use. It needs a build with
  [D-Bus](install.md#building) and a session bus.
- **The X server**: `xdg-screensaver reset` or `XResetScreenSaver`. It needs
  nothing.

While a program holds a request over D-Bus, a screen that is on stays on, and
the idle time does not lock it. The countdown starts again when the last program
lets go, and a program that exits or crashes lets go by itself. The request does
not stop anything that you ask for: Super + L, the main menu, Suspend and a
closed lid lock the screen as always. It also does not wake a screen that the
shell has made dark or locked, and a dark screen is still locked when the time
of its lock comes.

The shell can tell that the screen is locked only while the lock command runs, so
use a command that stays until the screen is unlocked (`i3lock -n`, not plain
`i3lock`). Otherwise a video that plays behind the lock keeps the display on.

Only one program of a session can offer the service, and tiny-shell takes it when
it starts, before the programs of the autostart. A screen saver or a locker that
offers it too (`xscreensaver`, `light-locker`...) does not get the requests then;
tiny-shell is meant to be used with `tiny-lock` or a plain locker. If another
program has the service already, tiny-shell says so on stderr and leaves the
requests to it. The requests of `org.gnome.SessionManager` are not answered.

## The keyboard

`[keyboard]` sets the layouts of the keyboard, with the names that `setxkbmap`
takes:

```ini
[keyboard]
layout = cz,us
variant = ,intl
options = grp:caps_toggle
indicator = yes
```

- `layout` is the layouts to switch between, up to four; the first one is used
  at the start. `variant` has one variant for each of them, empty for the
  default one (above: Czech, and the US layout with dead keys). `options` are
  the options of XKB, among them the keys that switch the layout (`grp:...`).
- Without `layout` the shell does not touch the keyboard, so what the X server
  has (from `/etc/default/keyboard`, `localectl` or the configuration of Xorg)
  stays.
  On [NomadBSD](https://nomadbsd.org/) leave it empty: `nomadbsd-setup` sets the
  layout itself, with `setxkbmap` and the configuration in `xorg.conf.d`, and
  IBus the input methods; a layout of the shell would replace that choice.
  `indicator = yes` works without `layout` too.
- With it, tiny-shell runs `setxkbmap` when it starts and whenever it is told to
  read the settings again (`tiny-shell --reload`), so `setxkbmap` has to be
  installed (every X installation has it, in the package `setxkbmap` or
  `x11-xkb-utils`). The shortcuts of the shell follow the layout.
- `indicator = yes` shows the layout in use in the panel, to the left of the
  clock (`cz`, as GNOME and macOS show it in the top bar). With more than one
  layout a click on it opens a menu of them, with a mark at the one in use, and
  a choice switches to it like the key that switches the layout. The indicator
  follows the layout of the X server, so it shows also a change made by a key or
  by another program, and it needs the XKB extension (every Xorg has it).
- The names of the layouts and the variants are in
  `/usr/share/X11/xkb/rules/evdev.lst`. A name has letters, digits, `_`, `-` and
  `:` and does not start with `-`.

The section Keyboard of `tiny-settings` sets all of it (see
[Applications](applications.md#settings)). Alt+Shift as the key that
switches the layout also catches the Alt+Shift+Tab of the window switcher, so
Caps Lock, Win+Space or another key is a better choice.

## The clock

The date and the time are at the right end of the panel. The text is made by
`strftime()` from `[panel] clock_format`, so the names of the days and months
and the order of the date follow the language of the session (`LC_TIME`, set by
`LANG` or `LC_ALL`): `%e` is the day, `%B` the name of the month (`čtvrtek 5
listopadu 15:33` in Czech, `Thursday 5 November 15:33` in English) and `%R` is
`HH:MM`. The default is `%A %e %B %R`, without the year. The clock is as wide as
the widest text of the format in a year, so the panel does not move, and it
changes at the start of every minute, so it does not show seconds. An empty
format removes the clock.

## Settings for GTK and Qt (XSETTINGS)

tiny-shell is the manager of settings of the screen, the way the
[XSETTINGS](https://specifications.freedesktop.org/xsettings-spec/latest/)
specification describes it: it owns the selection `_XSETTINGS_S0`, tells the
programs with the `MANAGER` message and keeps the settings in the property
`_XSETTINGS_SETTINGS` of its window. The programs that follow it (GTK 2 and 3,
Qt with the GTK platform theme, Firefox...) change at once when a setting
changes. The settings come from the configuration file:

- `Net/ThemeName`: `Adwaita-dark` for `[theme] style = dark`, `Adwaita` for
  light (GTK 2 and 3 can choose a dark theme only by its name; GTK 4 and
  libadwaita read the color scheme of the portal instead, not done yet)
- `Gtk/FontName`: the first family of `[theme] font`, `font_style` and
  `font_size`, like "DejaVu Sans Bold 12"
- `Xft/DPI`, `Gdk/UnscaledDPI` and `Gdk/WindowScalingFactor`: 96 dpi times
  `[display] scale`; the whole part of the scale is the factor of the windows
- `Gtk/CursorThemeName` and `Gtk/CursorThemeSize`: `[theme] cursor_theme` and
  `cursor_size`, when they are set
- `Xft/Antialias`, `Xft/Hinting`, `Xft/HintStyle` and `Xft/RGBA` from `[xft]`
  (what is not set is not published)

`tiny-settings`, `tiny-fonts`, `tiny-about` and `tiny-lock` read `Net/ThemeName`
from the manager of settings when they start and take the dark or the light
colors from it (a name that ends with `-dark` is the dark one). Without a
manager of settings they use `[theme] style`. A program that already runs
keeps its colors until it is started again.

A settings daemon that already runs (`gsd-xsettings`, `xsettingsd`) is left
alone and tiny-shell publishes nothing; the same happens with `[theme] xsettings
= no` (App theme in the section Applications of `tiny-settings`).

### The mouse pointer

The shell draws the pointer with the shapes of X (the arrow that points up and
left, the hand, the arrows of the edges, the watch while an application
starts). When tiny-shell is built with libXcursor (it is used when it is
installed, `make XCURSOR=0` builds without it), these shapes come from a cursor
theme: `[theme] cursor_theme` names it and `cursor_size` sets the size, which
is useful on a screen with a high DPI, where the default one is small. Without
the two keys the system decides. Without libXcursor the shell writes a message that
the theme is not used and keeps the cursors of the X server.

The theme is told to the other programs too: through the settings above
(`Gtk/CursorThemeName` and `Gtk/CursorThemeSize`, which GTK follows at once)
and through the X resources `Xcursor.theme` and `Xcursor.size`, which Xlib reads
when a program starts. A reload (`tiny-shell --reload`) changes the
pointer over the desktop at once; the frames of the windows that are open keep
their old shapes (the edges, the hand) until the windows are opened again.

## The system tray

There are two kinds of icons of programs: the ones of the XEMBED protocol
below and the [status icons](#status-icons-of-applications) of D-Bus.

The icons of programs (a network applet, a volume control, a messenger) are in
the panel, left of the clock, the newest one at the left end. tiny-shell is the
tray when it starts, the way the [System Tray
Protocol](https://specifications.freedesktop.org/systemtray-spec/latest/) and
[XEMBED](https://specifications.freedesktop.org/xembed-spec/latest/) say: it
owns the selection `_NET_SYSTEM_TRAY_S0`, tells the programs with the `MANAGER`
message, and a program asks for an icon with `_NET_SYSTEM_TRAY_OPCODE`. An icon
that the program hides (`_XEMBED_INFO`) takes no place, and one that the program
destroys is gone from the panel. The texts of balloons (`BEGIN_MESSAGE`) are not
shown.

### Status icons of applications

Most modern applications (Qt, Electron, programs with an app indicator,
messengers, cloud clients) do not use the protocol above but
**StatusNotifierItem** over the session bus. In a build with
[D-Bus](install.md#building), with a session bus, their icons are in the panel
too: tiny-shell is the `org.kde.StatusNotifierWatcher`.

- A **left click** activates the application, or opens its menu when it has
  nothing else; the **middle button** is its second action and the **wheel**
  scrolls it (many programs change the volume with it).
- A **right click** opens its menu (`com.canonical.dbusmenu`), with check
  marks and submenus that open inside of the menu. A menu that is higher than
  the screen is scrolled by the wheel.
- An icon is the one the application names (from its own directory or from the
  icon theme; a symbolic one gets the color of the panel) or the picture it
  sends. An application that asks for attention shows its attention icon, a
  passive one is not shown. The themes are searched in the XDG data directories,
  and in `/usr/local/share` also when `XDG_DATA_DIRS` does not list it.

Not shown: tooltips, the small overlay icon, animated attention icons and the
icons in the items of a menu. A program that was started before the shell
registers its icon when the watcher appears, which the usual libraries do.

`[panel] system_tray = no` (Tray icons in the section Panel & Dock of
`tiny-settings`) turns the tray off. Another tray that already runs is
left alone (there is a message and no tray in the panel), and the tray stops
when another one takes the selection; the icons go back to their programs, which
ask again when a tray announces itself. It turns the status icons of D-Bus off
too, and another `StatusNotifierWatcher` that runs is left alone in the same
way.

`make examples` builds `build/examples/tray_icon`, a program with one icon in
the tray and a menu with Quit. It draws one of the icons of the shell, so start
it with the data of the repository (`tools/run-xephyr.sh` already has it in
`XDG_DATA_DIRS`):

```sh
XDG_DATA_DIRS=$PWD/data:/usr/share build/examples/tray_icon
```

## Wallpaper

`build/tiny-wallpaper [-m fill|center|tile] [-s dark|light] [FILE]` draws a
picture as the background of the root window. Without arguments it uses
`[wallpaper] file` and `mode` of the configuration, so `tiny-shell` starts it
that way when a file is set, and again each time the size of the screen changes
(RandR, a new monitor): the window manager only watches the size of the root
window, it does not link the decoders. When the configuration has no
`[wallpaper] file` (an empty one means no wallpaper), the wallpaper is the one
that `make install` puts in `share/backgrounds/tiny-shell`: the hazel by day
(`tiny-shell-hazel-day-1920x1080.jpg`) for the light style and the hazel by night
(`tiny-shell-hazel-night-1920x1080.jpg`) for the dark one. It changes with the
style (also with `style = auto` at dawn and dusk, the plugin Theme and the actions `theme-dark`,
`theme-light` and `theme-toggle`: the shell starts the program again with `-s`); a wallpaper that is set in the file
does not. The modes:

- **fill** (the default): the picture is scaled to cover the screen and the part
  that sticks out is cut, from all the sides equally;
- **center**: not scaled, in the middle of the screen, black around it (or cut
  when it is bigger);
- **tile**: not scaled, repeated from the top left corner.

The formats are PNG and JPEG (baseline and progressive; the kind of the file is
found by its content, not by the extension). A transparent part is shown black.
A picture of more than 25 million pixels (a 5K screen has 14.7) or a file over
64 MB is refused with a message on stderr. The picture is decoded, drawn and
freed: the program does not stay in memory. The pixmap stays in the X server as
`_XROOTPMAP_ID` and `ESETROOT_PMAP_ID`, as `Esetroot` leaves it, and the next
run frees the old one. A screen of several monitors is one picture over all of
them. The picture does not change with the light and dark variants of the theme
when it is set in the file (the plain color does). The path must be absolute (or
start with `~/`), because the program starts in another directory. tiny-shell
watches the size of the screen only when a wallpaper is set in the file when it
starts, so the first wallpaper that you set in `tiny-settings` is drawn at once,
but it follows a change of the screen after the next login. A file that cannot
be read is reported on stderr and the plain color stays.

The plain color is the one of the style: blue-grey in the dark style and light
blue in the light one. The shell paints the screen with it as soon as it starts,
so a dark session is dark before the picture is drawn, and a session without a
wallpaper never shows the wrong one.

The decoder of photos is a second copy of `stb_image` in
`lib/third_party/vendor_photo.cc`, with only PNG and JPEG on: it is linked into
`tiny-wallpaper` only, so `tiny-shell` does not carry the JPEG code.

## Multiple monitors

The monitors are the ones of RandR (`XRRGetMonitors`, also the ones that `xrandr
--setmonitor` makes, e.g. to split a wide monitor). When RandR knows only one,
the screens of Xinerama are used (a nested Xephyr started with `+xinerama` has
them only there; such monitors have no names, so the position cannot be
changed). They are numbered from the left to the right, and from the top to the
bottom when two start at the same place; a monitor that shows the same picture
as another (a clone) is not counted. Without RandR the whole screen is one
monitor.

- **The shell is on the primary monitor.** `[monitors] primary` chooses it by
  its number or the name of its output; `auto` is the primary monitor of RandR
  (`xrandr --primary`), or the first one. The panel, the dock (and the strip
  that shows it), the launcher, the run dialog and the window switcher are
  there. A dock on every monitor is not done (the dock is one widget with one
  list of windows).
- **Windows.** A window that asks for a position of its own opens there. One
  that has none opens in the middle of the work area of its monitor, which is
  the monitor where the pointer is when the window comes without any position.
  A window is maximized to the work area of the monitor it is on (the monitor
  that has most of the frame), and fullscreen covers that monitor only. The
  panel
  takes the top of the primary monitor, the struts of other docks reduce the
  monitors they touch: a strut is measured from the edge of the whole screen (as
  `_NET_WM_STRUT` says), so a top strut does not touch a monitor that is below
  another one. A `_NET_WM_STRUT_PARTIAL` reserves only the part of the edge
  between its start and its end: a panel over the left monitor leaves the
  right one whole. A window is not made smaller than the minimum size of its
  client, even when the work area is smaller. `_NET_WORKAREA` is the work area
  of the primary monitor.
- **Position.** `[monitors] placement` puts the secondary monitor to the
  `right`, `left`, `above` or `below` the primary one by running `xrandr
  --output SECONDARY --right-of PRIMARY` (the program `xrandr` must be
  installed). With `keep` (the default) the layout of the system is left as it
  is. The command is run again when the monitors change, only when the placement
  is not as asked, and not twice in a row. `secondary` must be the name of an
  output for it to work (the monitors that `--setmonitor` made are not outputs).
- **Numbers.** Only `tiny-settings` shows them: while the section Displays is
  shown, the number, the name and the size of every monitor are in its corner,
  over all the windows (the primary one says so), and they go away when the
  section is left or the settings are closed (the settings ask the shell for it
  with the client message `_TINY_SHELL_MONITORS`).

Save in `tiny-settings` makes the shell read `[monitors]` again at once (the
same message), so the primary monitor and the position are changed without a new
login. A monitor that is plugged in or out,
or moved by `xrandr`, is used at once. The position needs a server with more
than one output: a nested X server like Xephyr has a single one, so there is
nothing to move there (try it on a real display, or `xrandr --listmonitors`
shows what the shell sees).

## Where the launcher looks for applications

The launcher (and the [menu of the applications](usage.md#the-menu-of-the-applications)) reads the `.desktop` files from the `applications` directory of
each of these, the first one wins when an application is in more of them:

1. `$XDG_DATA_HOME` (`~/.local/share` when it is not set)
2. the directories of `$XDG_DATA_DIRS`, in their order
   (`/usr/local/share:/usr/share` when it is not set)
3. `/usr/local/share`, if the list above does not have it

The last step is the only thing added on top of the XDG specification, the same
way as GNOME does it; you can move `/usr/local/share` to any place by listing it
in `XDG_DATA_DIRS`. Other prefixes (for example `/usr/pkg/share` on NetBSD)
belong to the session, so set them in `~/.config/tiny-shell/environment` (see
[how to start a session](install.md#starting-a-session)) or in `~/.xinitrc`.

An application is not listed when its file has `NoDisplay=true` or
`Hidden=true`, when the program named by `TryExec` is not installed, or when
`OnlyShowIn` does not name the desktop or `NotShowIn` does. The desktop is
`XDG_CURRENT_DESKTOP` (`tiny-shell` when the session does not set it; a list
like `ubuntu:GNOME` is taken in its order, the first of its desktops that the
file names decides). The dock does not find such an application either: a
window of it gets the icon that the window has, and a favorite of it is not in
the dock.

The launcher starts a program with the `PATH` of tiny-shell, so put
`~/.local/bin` and the like to `PATH` in the session too.

## Plugins

Each plugin has a section `[plugin.<id>]` (the id is the name of its directory,
for example `[plugin.weather]`). `enabled` switches it: `yes` or `no`; without it
the plugin follows its own default. The other keys are the settings of the
plugin; their names and values are described by the plugin. `tiny-settings`
(Plugins) writes these sections; see [Plugins](plugins.md).

```ini
[plugin.battery]
enabled = yes
percent = no
interval = 60

[plugin.brightness]
icon = no
keys = show

[plugin.network]
enabled = yes
ssid = yes
interval = 10

[plugin.system-monitor]
enabled = yes
swap = no
network_as = percent
link = 100
interval = 5

[plugin.theme]
enabled = yes

[plugin.weather]
enabled = yes
location = Prague
units = imperial
```

A plugin that is switched on or off, or has a setting changed, is started or
stopped when the files are read again, without a restart of the shell. A value
that is not valid for the setting (not one of the choices, out of the range) is
ignored and the default is used. `tiny-shell --info` does not list the plugins.

## Command line

```
tiny-shell [--replace] [--info] [--reload] [--version] [--help]
```

`--replace` takes over from a window manager that is already running, the way
ICCCM describes it (the `WM_S0` selection): the old one is asked to leave and
tiny-shell starts when it has gone. Another window manager started with its own
`--replace` takes over from tiny-shell in the same way. Window managers that do
not use the selection (for example twm) have to be stopped first. `--info`
prints what tiny-shell is and which settings it uses. `--reload` tells the
tiny-shell that runs on the display to read the configuration files again; it is
the same as `kill -HUP` of its process, but it is a message to the window
manager over X (the window manager is found through
`_NET_SUPPORTING_WM_CHECK`), so no process is signalled and it works on the
computer where tiny-shell runs and on another one that has the same display. What changes at once: the colors (`[theme]
style`), the favorites, the commands, the wallpaper, the clock, the plugins, the system tray,
the mode and the bar of the dock, the keyboard, `[xft]` and what the programs are told by XSETTINGS. The
scale and the font of the shell itself need a restart (a message says so).
`SIGTERM` and `SIGINT` end tiny-shell.
