# Plugins

Plugins add small things to the panel: the charge of the battery, the volume,
the brightness, the weather, a monitor of the processor. A plugin is a few lines of [Lua](https://www.lua.org/)
that tiny-shell runs for you; it can show a text or a button in the panel, ask a
program of the system for what it needs, and have settings of its own.

Seven plugins come with tiny-shell:

| Plugin | What it does | Switched on |
| ------ | ------------ | ----------- |
| **Battery** | A battery with the percentage next to it. The icon follows the charge (full, good, low, empty) and has a bolt while the computer is on mains (charging or full). A click shows the state in words. Linux, FreeBSD, OpenBSD and NetBSD; a computer without a battery shows nothing. | yes |
| **Network** | The connection of the computer: a cable, or the Wi-Fi with the strength of its signal. A click lists every adapter with its addresses and speed and the Wi-Fi networks in range, and lets you connect, disconnect and turn an adapter off. Below is what each system can do. | yes |
| **System monitor** | The load of the computer: the processor, the memory, the swap and the network, each as a button with an icon and a number that you can switch off alone. A click opens the details. Linux, FreeBSD, OpenBSD and NetBSD. See below. | no |
| **Volume** | The speaker with the level of the volume. The wheel over it and the keys of the volume change the volume and show it on the screen; a click opens a mixer with the output and its balance, the microphone, the programs that play and the choice of the devices. Without sound the icon stays, dimmed. Linux, FreeBSD, OpenBSD and NetBSD. See below. | yes |
| **Brightness** | The keys of the brightness change the brightness of the screen and show it on the screen. On a computer with a backlight it also puts a sun in the panel (it can be switched off): the wheel over it changes the brightness, a click opens a slider. Linux, FreeBSD, OpenBSD and NetBSD. See below. | yes |
| **Theme** | A button with a moon (the dark colors), a sun (the light ones) or a half circle (the colors by the time of day). A click changes to the next one at once. See below. | no |
| **Weather** | The symbol of the weather and the temperature, from [open-meteo.com](https://open-meteo.com/) (free, no account; needs `curl`). A click opens a window like the one of GNOME: the town, the weather now, the feeling, the humidity, the wind, the pressure and the forecast for the next five days. Nothing changes by itself. | no, it needs a town first |

How to write your own is in [Writing plugins](developers/plugins.md).

## The battery

![The battery in the panel and its window, the light style](static/screenshots/plugin-battery-light.png)
![The battery in the panel and its window, the dark style](static/screenshots/plugin-battery-dark.png)

The icon shows how full the battery is (full, good, low, empty) and the
percentage can be shown next to it. While the computer is on mains, whether it
charges or the battery is full, the icon has a bolt. A click opens a window with
the state in words: *Charging*, *On battery* (with a reminder to connect the
charger when the charge is low) or *Fully charged, on mains*. A computer without
a battery shows nothing, and so does a bay with the battery taken out. With
several batteries the charge is their average.

The plugin reads the charge where the system keeps it, so it needs no extra
program except on OpenBSD and NetBSD:

| System | Where the charge comes from |
| ------ | --------------------------- |
| Linux | `/sys/class/power_supply` (the batteries of the computer, not of a mouse or a pad) |
| FreeBSD, DragonFly | `sysctl hw.acpi.battery` |
| OpenBSD | `apm` |
| NetBSD | `envstat` (the sensors of `acpibat` and `acpiacad`; the charge is a share of the last full capacity, so a worn battery is shown as full when it holds all that it can) |

## The network

![The network in the panel and its window, the light style](static/screenshots/plugin-network-light.png)
![The network in the panel and its window, the dark style](static/screenshots/plugin-network-dark.png)

The icon in the panel shows the connection that the computer uses: a cable, or
the Wi-Fi as a symbol of waves that fill up with the strength of the signal (the
whole symbol is drawn dimmed and the strength over it). Without a connection it
shows a Wi-Fi that is off, or a cable that is out. A computer without a network
card shows nothing. In the settings of the plugin the name of the Wi-Fi can be
shown next to the icon.

A click opens a window with **every adapter**, one section for each, like the
main menu:

- **Ethernet**: connected or not, the speed, the name of the connection, the
  IPv4 and IPv6 addresses (the link-local ones only when there is no other), and
  a row to turn the cable off and on.
- **Wi-Fi**: the network that it is connected to, with the signal, the band
  (2.4, 5 or 6 GHz), the speed, the security and the addresses; **Disconnect**
  and a row to turn the Wi-Fi off and on. Below, the **networks in range**, the
  strongest first, with the strength of the signal, the band, a lock when the
  network has a password and **Saved** for the ones that the computer knows.
  A click connects; a network that needs a password asks for it in the window.

The window is scrolled when it is higher than the screen (the wheel, Page Up and
Page Down, the arrows) and follows the changes of the network while it is open.
The networks are searched for when the window opens and every 15 seconds while
it is open; nothing is searched for while it is closed, as that costs power.

What the plugin can do depends on the system:

| System | Looks | Changes |
| ------ | ----- | ------- |
| Linux with NetworkManager (`nmcli`) | everything above | connect, disconnect, turn on and off, a new network with a password |
| Linux without it | state, addresses, speed, and the signal (`ip` is needed, `iw` gives the name of the Wi-Fi) | no |
| FreeBSD, OpenBSD, NetBSD, DragonFly | state, addresses, speed, the name of the Wi-Fi and its signal where `ifconfig` tells it | no, use the tools of the system |

A row that you may not use is shown dimmed with the reason under it: the
adapter is not managed by NetworkManager (a static address in the configuration
of the system), the policy of the system does not allow the change for your user,
or the system is not one that the plugin can change yet. The addresses are
always shown.

The password goes to `nmcli` on its standard input, not in its arguments, so it
is not seen in the list of processes, and it is wiped from the window when the
window closes. NetworkManager saves the network the way it saves the networks
that other programs add.

A network is **Saved** when NetworkManager has a connection with the name of the
network (the name that it gives a connection it makes). A new network that does
not connect, for example for a wrong password, is not kept.

Not there yet: networks with a hidden name, the login of an enterprise network
(802.1X; a saved one can be connected), VPN, and settings of an address. The
plugin is made of a part that shows (`view.lua`) and one backend for each kind of
system (`nm.lua`, `sys.lua`, `bsd.lua`), so another system is another file, see
[Writing plugins](developers/plugins.md#a-bigger-plugin-the-network).

The settings are **Show the name of the Wi-Fi** (no by default) and **Seconds
between the checks** (10; the window checks every 3 seconds while it is open).

## The system monitor

![The system monitor in the panel and the window of the processor, the light style](static/screenshots/plugin-system-monitor-light.png)
![The system monitor in the panel and the window of the processor, the dark style](static/screenshots/plugin-system-monitor-dark.png)

Four things of the computer, each one is a button in the panel with an icon and
a number, and each one can be switched off in the settings of the plugin:

| Button | Shows | The window has |
| ------ | ----- | -------------- |
| **Processor** | how much of the time the processors were busy, all of them together, in percent | the time spent in programs, in the system and idle |
| **Memory** | how much of the memory the programs use, in percent. The cache and the buffers do not count, because the system gives them back when a program asks, as `free` shows it | used, free and the total memory |
| **Swap** | how much of the swap is in use, in percent. A computer without swap shows no button | used, free and the total swap |
| **Network** | the **download** (an arrow down) and the **upload** (an arrow up) of all the network cards together, as a speed (`12K`, `1.2M`) or in percent of the speed of the link | the two speeds now and what was received and sent since the plugin started |

The loopback does not count, and neither do the virtual adapters that carry the
traffic of a real card (a bridge, a tunnel, a VLAN, `docker0`, `virbr0`, a pair
of `veth`), because their bytes would be counted twice. A computer with no
network card shows no network buttons. The numbers are read from the counters of
the system at a pace that you choose (2 seconds by default); the load and the
speed are the change since the last look, so right after the start the buttons
show `--` for the length of one check.

The symbol of the swap is the disk, because that is where the swap is; the
network uses the symbols of receiving and transmitting that GNOME has.

The settings are **Show the processor**, **Show the memory**, **Show the swap**,
**Show the download** and **Show the upload** (all of them yes; the two speeds
can be switched off one by one, the window of either shows both),
**Show the network as** (the speed, or the percent of the link),
**Speed of the link** (in Mbit/s; it is what 100 % means when the network is
shown in percent, 1000 by default, because the plugin does not know how fast the
Wi-Fi is) and **Seconds between the checks** (1 to 60).

Where the numbers come from:

| System | The processor | The memory | The swap | The network |
| ------ | ------------- | ---------- | -------- | ----------- |
| Linux | `/proc/stat` | `/proc/meminfo` (`MemAvailable`) | `/proc/meminfo` | `/proc/net/dev`, only the cards that have a `device` in `/sys/class/net` |
| FreeBSD | `sysctl kern.cp_time` | `sysctl vm.stats.vm.*` (the free and the inactive pages are not used) | `swapinfo` | `netstat -ibn` |
| OpenBSD | `sysctl kern.cp_time` | `top` (the free memory and the cache are not used) | `swapctl` | `netstat -ibn` |
| NetBSD | `sysctl kern.cp_time` | `vmstat -s` (the cached pages of files are not used) | `swapctl` | `netstat -ibn` |

Every system calls "used memory" something a little different, so the number
may differ from the one that another program shows by a few percent. DragonFly
BSD and macOS are not supported yet; the plugin says so in the log and shows
nothing.

## The volume

![The volume in the panel and its mixer, the light style](static/screenshots/plugin-volume-light.png)
![The volume in the panel and its mixer, the dark style](static/screenshots/plugin-volume-dark.png)

The icon in the panel is the speaker with as many waves as the volume is high,
and a crossed speaker while the sound is muted. **The wheel over the icon**
changes the volume by 5 % a step; the new level is shown for a moment in a pill
at the bottom of the screen. Turning the volume up also ends the mute. The wheel
stops at 100 %; a higher level that another program set is kept until you turn it
down.

![The on-screen display of the volume, the light style](static/screenshots/osd-volume-light.png)
![The on-screen display of the volume, the dark style](static/screenshots/osd-volume-dark.png)

**The keys of the volume** of a keyboard do the same: the keys up and down
change the volume by a step and show it, the mute key mutes the output or ends
the mute, and the key of the microphone (where the keyboard has one) mutes the
microphone, with a pill that says so. When another program already has a key
(`xbindkeys`, a daemon of a desktop), the plugin leaves it to it and says so in
the log.

**A click opens the mixer:**

- **Output**: the level, under it the **balance** (in the middle both sides play
  as loud; to a side, the other one gets weaker) and the button that mutes. The
  wheel and the level keep the balance.
- **Microphone**: its level and mute.
- **Applications**: one column for every program that plays.
- **Choosing a device**: the name of the device is shown when the pointer is on
  **Output** or **Microphone**. With more devices the name has an arrow; a click
  on it opens the list, the one in use is marked, and a click on another one
  switches to it (where the system lets the device be changed, see below).

The sliders are dragged or turned by the wheel, and everything can be done with
the keyboard (Tab, the arrows, `m` to mute). Outputs with nothing plugged into
them are not offered.

When there is no sound to control (the sound server does not run, the computer
has no sound card, the program is missing), the icon is **dimmed instead of
hidden**, so it can be told from a plugin that is off; the window says what is
wrong, and the plugin tries again by itself.

The plugin uses the first of these that answers:

| System | Program | What it can do |
| ------ | ------- | -------------- |
| Linux: PulseAudio, or PipeWire with `pipewire-pulse` | `pactl` (16 or newer) | everything above |
| Linux: PipeWire | `wpctl` (WirePlumber), `pw-dump` and `pw-cli` | everything above |
| Linux, ALSA without a sound server | `amixer` | the volume, the balance, the microphone and the other controls of the card; no programs and no choice of the device |
| FreeBSD where a PulseAudio server runs | `pactl` | everything above |
| FreeBSD | `mixer` | the volume, the balance, the recording level (`rec`) and the other controls of the card; the card can be changed only by the administrator |
| OpenBSD | `sndioctl` | the volume, the balance, the microphone, the programs that play, and the choice of the device when `sndiod` has more of them |
| NetBSD | `mixerctl`, `audiocfg` | the volume, the balance, the recording level (where the card has one) and the other controls of the card; the cards are listed but not changed |

The other controls of a card stand beside the output and the microphone, after
a line. Their names are the ones of the system; only on NetBSD `inputs.line` and
its like, which say how loud an input is *played*, not recorded, are called
**Line playback** and so on, with the name of the system in a tooltip. A card
without a recording level has no microphone in the mixer. DragonFly BSD and
macOS are not supported yet; the plugin says so in the log and shows nothing.

The settings are **Show the volume in percent** (no by default), **Step of the
wheel and of the keys** (5 %), **Keys of the volume** and **Seconds between the
checks** (3): how soon a change made by another program is seen in the panel.
The keys of the volume can **change the volume and show it**, **only show the
volume**, for a system that changes it on its own (the kernel of OpenBSD does
it, and the keys would then change it twice), or be **left to other programs**.
The default, **automatically**, only shows it on OpenBSD and changes it
elsewhere. A held mute key mutes once, not on and off with its repeat.

## The brightness

![The brightness in the panel and its slider, the light style](static/screenshots/plugin-brightness-light.png)
![The brightness in the panel and its slider, the dark style](static/screenshots/plugin-brightness-dark.png)

**The keys of the brightness** of a laptop make the screen brighter or darker by
a step (5 %) and show the new level for a moment in a pill at the bottom of the
screen, like the volume does. The keys go down to 1 %, never to a black screen;
a lower level that the system set is kept until you turn it up.

![The on-screen display of the brightness, the light style](static/screenshots/osd-brightness-light.png)
![The on-screen display of the brightness, the dark style](static/screenshots/osd-brightness-dark.png)

When a backlight is found, a sun is shown in the panel: **the wheel over it**
changes the brightness as the keys do, and **a click opens a slider** with the
level. A computer without a backlight (a desktop with a monitor) shows no icon,
and a key of the brightness shows only a pill that says why. A backlight that
nothing can change still has the icon; the pill of a key and the window say why. The icon can be
switched off in the settings; the keys work without it.

The plugin uses the first of these that finds a backlight:

| System | Program | Notes |
| ------ | ------- | ----- |
| Linux | `/sys/class/backlight` (the one of the firmware, then of the platform, then of the graphic card) | it is read there without a program; a change asks logind by `busctl` or `dbus-send` (the user of the session may change it without root), or runs `brightnessctl` (by its rule of udev); the first one that works is kept |
| Linux, and the BSD systems where X has the backlight | `xbacklight` (of X.Org, or of acpilight) | the driver of X must know the backlight (RandR) |
| FreeBSD 13 and newer | `backlight` | the user needs the right to `/dev/backlight/backlight0` (the group `video`) |
| OpenBSD | `xbacklight`, then `wsconsctl display.brightness` | `wsconsctl` needs the right to `/dev/ttyC0` |
| NetBSD | `sysctl hw.acpi.acpiout<N>.brightness` (the first output with a brightness), then `xbacklight` | only root may change it by `sysctl`; the hotkeys of many laptops change it in the firmware or by ACPI, where X does not see them |

When a change fails (no right to the backlight), the window of the slider says
so and the plugin reads the system again.

The settings are **Show the icon in the panel** (yes), **Show the brightness in
percent** (no), **Step of the keys and of the wheel** (5 %) and **Keys of the
brightness**: **change the brightness and show it**, **only show the
brightness**, for a system that changes it on its own (the firmware of many
laptops and the kernel of OpenBSD do it, and the keys would then change it
twice), or **leave the keys to other programs**. The default,
**automatically**, only shows it on OpenBSD and changes it elsewhere; where it
can't be read then, nothing is shown and the log says why. A key that another
program already has (`xbindkeys`, a daemon of a desktop) is left to it, and the
plugin says so in the log.

## The theme

![The theme button in the panel, the light style](static/screenshots/plugin-theme-light.png)
![The theme button in the panel, the dark style](static/screenshots/plugin-theme-dark.png)

The button shows the mode in use, a moon for the dark colors, a sun for the
light ones and a half circle for the colors that follow the time of day
(`[theme] style = auto`), and a click changes to the next one at once: the panel, the dock,
the launcher, the title bars of the windows, the wallpaper (when it follows the
style) and the programs that follow the settings of the shell (GTK and the like)
all change. The plugin is off until you switch it on in `tiny-settings`
(Plugins); it has no settings.

A click goes through the dark colors, the light colors and the colors by the
time of day, and again. Choosing the dark or
the light colors stops the following of the clock, until a click gets back to
the third mode, a reload that changes the style in the file, or a restart.

The change lasts until the shell is restarted: what stays is `[theme] style` in
`tiny-shell.ini`, which `tiny-settings` writes. When the style in the file
changes (in `tiny-settings`, or by hand and a reload), the button follows it; a
style that the file already has is not applied again, so a click that switched
away from it stays until the file says something else or the shell restarts.

## The weather

![The weather in the panel and its window, the light style](static/screenshots/plugin-weather-light.png)
![The weather in the panel and its window, the dark style](static/screenshots/plugin-weather-dark.png)

The panel shows the symbol of the weather and the temperature. A click opens the
window with the town, the weather now (the feeling, the humidity, the wind, the
pressure, the rain, the lowest and the highest temperature of today) and the
forecast for the next five days. The data come from
[open-meteo.com](https://open-meteo.com/) with `curl`; the plugin is off until
you give it a town. The settings are in [the next part](#the-settings-of-a-plugin).

## Switching plugins on and off

Open `tiny-settings` and choose **Plugins**. The section lists every plugin that
is installed, with a box that is filled when the plugin runs and where the plugin
comes from:

- **System**: it came with tiny-shell (or with a package of your system).
- **User**: you copied it to your own directory (see below).
- **User, replaces 1.0**: you have a plugin with the same name as a system one;
  yours is used and the list says which version it replaces.
- **Broken**: its `plugin.ini` or `plugin.lua` is wrong, the line under the list
  tells what. A broken plugin can't be switched on.

| Key or click | What it does |
| ------------ | ------------ |
| Space, a click on the row | Switches the plugin on or off |
| Right, the button **Settings…** | Opens the settings of the plugin, when it has some |
| Delete | Marks a plugin of yours to be removed when you save (the directory is deleted) |
| Return, **Save** | Saves, and the shell starts and stops the plugins at once, without a restart |
| Escape, **Cancel** | Closes `tiny-settings` without writing anything |

## The settings of a plugin

A plugin that has settings shows them as a list: a choice goes through its
values with a click or the arrows, a text is typed, a number is typed and must be
in the range that the plugin says. The Battery has whether to show the
percentage and how often to look; the System monitor has a switch for each of
the things that it shows; the Weather has the town, the units (Celsius
or Fahrenheit) and how often to update.

The values are saved in your `tiny-shell.ini` in the section of the plugin:

```ini
[plugin.weather]
enabled = yes
location = Prague
units = metric
interval = 30
```

`enabled` is the switch; the other keys are the settings of that plugin. You can
edit the file by hand as well; the shell reads it again after `SIGHUP` or
`tiny-shell --reload`.

## Where plugins are

A plugin is a directory with the name of the plugin, as for the extensions of GNOME
Shell. The shell looks in

1. `$XDG_DATA_HOME/tiny-shell/plugins/` (`~/.local/share/tiny-shell/plugins/`): your plugins,
2. `tiny-shell/plugins/` in each of the `$XDG_DATA_DIRS` (`/usr/local/share` and
   `/usr/share` by default): the plugins of the system. `make install` puts the
   ones of tiny-shell into `$PREFIX/share/tiny-shell/plugins/`.
3. `/usr/local/share/tiny-shell/plugins/`, if `$XDG_DATA_DIRS` does not list it,
   as for [the applications](configuration.md#where-the-launcher-looks-for-applications).

To install a plugin that you have downloaded, copy its directory to the first
place and switch it on in the list:

```sh
mkdir -p ~/.local/share/tiny-shell/plugins
cp -r some-plugin ~/.local/share/tiny-shell/plugins/
tiny-shell --reload
```

To remove it, delete it in the list (Delete, then Save) or delete the directory.
Plugins of the system can only be switched off, not deleted from there.

To try the plugins of a source tree that is not installed, run the shell with
`XDG_DATA_DIRS=$PWD/data:/usr/share build/tiny-shell` (`tools/run-xephyr.sh`
does it).

## A plugin is a program

A plugin can run any program and read any file that you can. Install only the
plugins that you trust, as you would any other program. A plugin cannot freeze
the shell: a program that it starts runs in the background, and a function that
runs for more than two seconds is stopped. An error in a plugin stops only that
plugin; the message is on the standard error of tiny-shell (the file of your
session, `~/.xsession-errors` in many systems).

## Without Lua

The plugins need Lua 5.3 or newer (`liblua5.4-dev`, `lua-devel`, `lua5.4-dev`
and `lua54` on the BSD systems). The build uses it when it finds it; `make LUA=no`
builds a shell without plugins that is a little smaller, and `make LUA=yes` fails
when Lua is not found. In `tiny-settings` the section Plugins of such a build
says "Not supported"; the button **Manage…** still opens the list. See
[Installation](install.md).
