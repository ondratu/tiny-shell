# Plugins

Plugins add small things to the panel and the dock. They are written in
[Lua](https://www.lua.org/), and nine come with tiny-shell:

| Plugin | What it shows | On by default |
| ------ | ------------- | ------------- |
| [Battery](#the-battery) | the charge of the battery | yes |
| [Network](#the-network) | the connection, the Wi-Fi networks | yes |
| [Bluetooth](#the-bluetooth) | the paired devices, connecting them | yes |
| [Removable media](#the-removable-media) | USB disks and memory cards in the dock: opening, safe removal | yes |
| [System monitor](#the-system-monitor) | the processor, the memory, the swap, the network | no |
| [Volume](#the-volume) | the volume and a mixer | yes |
| [Brightness](#the-brightness) | the brightness of the screen | yes |
| [Theme](#the-theme) | a button that switches the dark and the light colors | no |
| [Weather](#the-weather) | the weather and the forecast | no, it needs a town |

Where they are in the panel, and in which order, is described in
[The panel](usage.md#the-panel).

They work on Linux, FreeBSD, OpenBSD and NetBSD, except the bluetooth and the
removable media ones, which need BlueZ and UDisks and so Linux. How to write
your own is in [Writing plugins](developers/plugins.md).

## The battery

![The battery in the panel and its window, the light style](static/screenshots/plugin-battery-light.png)
![The battery in the panel and its window, the dark style](static/screenshots/plugin-battery-dark.png)

The icon shows the charge, with a bolt while the computer is on mains; a click
says whether it charges. A computer without a battery shows nothing. A low
charge is told on the screen once (and again when it gets lower), and not
while the computer is on mains. At a critical charge the computer can suspend or
hibernate by itself, which helps on a computer that nobody watches: after a
warning of 30 seconds, and only if the charge is still critical then; the screen
is locked first. If the computer wakes up and the charge is still critical, it
warns again. It is off by default, and a computer that can't suspend or
hibernate (see [the configuration](configuration.md)) only gets the warning.

It follows the changes at once when UPower is running; without it the charge is
read every few seconds. It needs `apm` on OpenBSD and `envstat` on NetBSD.

Settings: show the percentage, warn when the charge is low, what to do at a
critical charge (nothing, suspend or hibernate), seconds between the checks
(they are for a computer without UPower).

## The network

![The network in the panel and its window, the light style](static/screenshots/plugin-network-light.png)
![The network in the panel and its window, the dark style](static/screenshots/plugin-network-dark.png)

The icon shows the cable or the strength of the Wi-Fi. A click opens every
adapter with its addresses and speed, and the Wi-Fi networks in range; a click
on a network connects to it and asks for a password when it needs one.

| System | Shows | Changes |
| ------ | ----- | ------- |
| Linux with NetworkManager (`nmcli`) | everything | connect, disconnect, turn on and off |
| Linux without it (`ip`, `iw`) | the state, the addresses, the signal | no |
| BSD (`ifconfig`) | the state, the addresses, the signal | no |

Not supported yet: hidden networks, enterprise login (802.1X), VPN.

Settings: show the name of the Wi-Fi, seconds between the checks.

## The bluetooth

![Bluetooth in the panel and its window, the light style](static/screenshots/plugin-bluetooth-light.png)
![Bluetooth in the panel and its window, the dark style](static/screenshots/plugin-bluetooth-dark.png)

The icon shows whether Bluetooth is on. A click opens a switch and the paired
devices with the battery of those that tell it; a click on a device connects it
or disconnects it. While the window is open the controller looks for new
devices (for a minute), and they are listed under "Nearby": a click on one pairs
it, trusts it and connects it. A device that asks for a PIN or a code can't be
paired here yet: pair it with `bluetoothctl` or the tool of your system, and it
shows in the list. When there is nothing to show (no controller, no BlueZ, the
service is not running) the icon is grey, and the window says "Not Available"
and why.

It works where BlueZ does, which is Linux; the list follows the devices as they
change. A computer without D-Bus uses `bluetoothctl` and looks every few
seconds, and does not look for new devices. The BSD systems have other
Bluetooth stacks, so the icon is grey there.

Settings: show the number of connected devices, seconds between the checks (for
a computer without D-Bus).

## The removable media

![Removable media in the dock, the light style](static/screenshots/plugin-removable-media-light.png)
![Removable media in the dock, the dark style](static/screenshots/plugin-removable-media-dark.png)

Every USB disk or memory card that is plugged in has an icon in the
[dock](usage.md#the-dock-and-the-favorite-applications), after the
applications, and it goes away when the disk is taken out. A dot under the icon
says that the disk is mounted. A click mounts it when it is not and opens its
folder in the file manager of your system (`xdg-open` knows which one it is, so
there must be one for folders). The right button opens a menu with the name of
the disk, what is known of its volume (the name, the size, whether it is
mounted or read only), "Open" and "Eject": that unmounts all its volumes and
switches the disk off, and the shell says on the screen when it can be pulled
out. A disk that can't be switched off has "Unmount" in place of "Eject". A disk
with several volumes has a line "Open" for each of them, and a click on its icon
opens the one that is mounted, else the first. When something is wrong (a program has a file open on the
volume, you may not mount it) the shell says so on the screen.

It talks to UDisks (`udisksd`) over D-Bus and hears when a disk comes and goes.
The system disks that UDisks marks as such are not listed, nor are encrypted
volumes. Without D-Bus or UDisks no icon is shown; it works where UDisks does,
which is Linux. When `udisksd` is installed but not running, the plugin starts
it (over D-Bus), as a file manager does. The icons are in the dock, so they are
seen when the dock is (see `[dock] mode` in [The dock](usage.md#the-dock-and-the-favorite-applications)).

## The system monitor

![The system monitor in the panel and the window of the processor, the light style](static/screenshots/plugin-system-monitor-light.png)
![The system monitor in the panel and the window of the processor, the dark style](static/screenshots/plugin-system-monitor-dark.png)

Buttons for the load of the processor, the used memory and swap, and the
download and upload speed; a click shows the details.

Settings: which buttons to show, the network as a speed or as a percent of the
link speed, seconds between the checks.

## The volume

![The volume in the panel and its mixer, the light style](static/screenshots/plugin-volume-light.png)
![The volume in the panel and its mixer, the dark style](static/screenshots/plugin-volume-dark.png)

The wheel over the icon and the volume keys change the volume and show it at
the bottom of the screen; the mute keys mute the output and the microphone.

![The on-screen display of the volume, the light style](static/screenshots/osd-volume-light.png)
![The on-screen display of the volume, the dark style](static/screenshots/osd-volume-dark.png)

A click opens the mixer: the output with its balance, the microphone, the
programs that play, and a click on the name of a device chooses another one.
Without sound the icon is dimmed and the mixer says why.

A change made elsewhere (another mixer, a plugged headset) shows at once on
Linux, OpenBSD and FreeBSD with PulseAudio, otherwise at the next check. With
`wpctl` a change of the default device also waits for the check.

| System | Program |
| ------ | ------- |
| Linux | `pactl` (PulseAudio, PipeWire), `wpctl` (PipeWire) or `amixer` (ALSA, with `alsactl`) |
| FreeBSD | `pactl` or `mixer` |
| OpenBSD | `sndioctl` |
| NetBSD | `mixerctl`, `audiocfg` |

With `amixer` and the BSD mixers there is no list of programs. The device can be
chosen with PulseAudio, PipeWire, `sndiod`, and on FreeBSD and NetBSD when the
system lets you change its default one (usually only the administrator).

Settings: show the percentage, the step, the keys (change and show, only show,
or leave them to other programs; on OpenBSD the kernel changes the volume
itself, so the default only shows it), seconds between the checks (for what is
not seen at once).

## The brightness

![The brightness in the panel and its slider, the light style](static/screenshots/plugin-brightness-light.png)
![The brightness in the panel and its slider, the dark style](static/screenshots/plugin-brightness-dark.png)

The brightness keys change the brightness of the screen and show it at the
bottom of the screen.

![The on-screen display of the brightness, the light style](static/screenshots/osd-brightness-light.png)
![The on-screen display of the brightness, the dark style](static/screenshots/osd-brightness-dark.png)

A computer with a backlight has a sun in the panel: the wheel over it changes
the brightness, a click opens a slider. When the brightness can't be changed,
the slider or the message of the key says why.

| System | What is used |
| ------ | ------------ |
| Linux | `/sys/class/backlight` with logind, `brightnessctl` or `xbacklight` |
| FreeBSD | `backlight` (the group `video`) or `xbacklight` |
| OpenBSD | `xbacklight` or `wsconsctl` |
| NetBSD | `sysctl` (root only) or `xbacklight` |

Settings: show the icon, show the percentage, the step, the keys (as for the
volume).

## The theme

![The theme button in the panel, the light style](static/screenshots/plugin-theme-light.png)
![The theme button in the panel, the dark style](static/screenshots/plugin-theme-dark.png)
![The theme button in the panel, the style by the time of day](static/screenshots/plugin-theme-auto.png)

A moon for the dark colors, a sun for the light ones, a half circle for the
colors by the time of day. A click switches to the next one, until the shell is
restarted; to keep a choice set it in `tiny-settings`.

## The weather

![The weather in the panel and its window, the light style](static/screenshots/plugin-weather-light.png)
![The weather in the panel and its window, the dark style](static/screenshots/plugin-weather-dark.png)

The weather and the temperature; a click shows the details and the forecast for
five days. The data come from [open-meteo.com](https://open-meteo.com/) and
need `curl`.

Settings: the town, the units, minutes between the updates.

## Switching plugins on and off

In `tiny-settings`, **Plugins** lists the installed plugins: Space or a click
switches one, **Settings…** opens its settings, Delete removes one of yours and
**Save** applies it at once. A plugin marked **Broken** has an error, the line
under the list says which.

The settings are saved in `tiny-shell.ini`, see
[Configuration](configuration.md#plugins).

## Where plugins are

Your plugins are in `~/.local/share/tiny-shell/plugins/`, the system ones in
`tiny-shell/plugins/` of `$XDG_DATA_DIRS`. A plugin of yours with the name of a
system one replaces it. To install a plugin, copy its directory there:

```sh
mkdir -p ~/.local/share/tiny-shell/plugins
cp -r some-plugin ~/.local/share/tiny-shell/plugins/
tiny-shell --reload
```

A plugin can run any program and read any file that you can: install only the
ones you trust. Its errors go to the log of the session
(`~/.xsession-errors` on many systems).

## Without Lua

The plugins need Lua 5.3 or newer; `make LUA=no` builds the shell without them.
See [Installation](install.md).
