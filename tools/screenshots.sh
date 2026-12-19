#!/bin/sh
# Take the screenshots of the documentation (doc/static/screenshots/).
#
# It is not a part of any build: run it by hand when the look of the shell
# changes much, and commit the pictures. The shell runs in a virtual X server
# (Xvfb) with a configuration of its own in a temporary directory, so the
# settings of the user are not touched.
#
#   tools/screenshots.sh                  # build/ must be built (make)
#   FAVORITES='a.desktop;b.desktop' tools/screenshots.sh
#
# Needs: Xvfb, xdotool and ImageMagick (convert, import), and the programs of
# the favorites for their icons (the desktop files are searched in the data
# directories of the user and of the system, like the shell does).
#
# Variables:
#   FAVORITES  the ids of the desktop files in the dock, from the left
#   TERMINAL   the program in the window of the screenshots (default kitty)
#   SIZE       the size of the screen (default 1440x900)
#   OUT        the directory of the pictures (default doc/static/screenshots)

set -e
cd "$(dirname "$0")/.."
ROOT=$PWD

FAVORITES=${FAVORITES:-"firefox-esr.desktop;kitty.desktop;cz.zeropage.Formiko.desktop;nvim.desktop;cz.zeropage.Reto.desktop"}
TERMINAL=${TERMINAL:-kitty}
SIZE=${SIZE:-1440x900}
DISPLAY_NUMBER=${DISPLAY_NUMBER:-97}
OUT=${OUT:-$ROOT/doc/static/screenshots}

for tool in Xvfb xdotool convert import; do
    command -v "$tool" >/dev/null || { echo "$tool is needed" >&2; exit 1; }
done
[ -x build/tiny-shell ] || { echo "run make first" >&2; exit 1; }

WORK=$(mktemp -d)
PIDS=
cleanup() {
    for pid in $PIDS; do kill "$pid" 2>/dev/null || true; done
    rm -rf "$WORK"
}
trap cleanup EXIT INT TERM

mkdir -p "$OUT" "$WORK/config" "$WORK/shots"
DISPLAY=:${DISPLAY_NUMBER}
export DISPLAY
# The language of the dates in the panel, the same on every machine
export LC_ALL=C.UTF-8 LANG=C.UTF-8
export XDG_CONFIG_HOME="$WORK/config"
# The icons and the desktop files of the repository first, then the ones of the
# user (the favorites are found there)
export XDG_DATA_DIRS="$ROOT/data:${XDG_DATA_HOME:-$HOME/.local/share}:/usr/local/share:/usr/share"
export PATH="$ROOT/build:$PATH"
# kitty and other terminals that draw with OpenGL
export LIBGL_ALWAYS_SOFTWARE=1 GDK_BACKEND=x11 QT_QPA_PLATFORM=xcb
# the programs must not find the Wayland session of the user, or they open there
unset WAYLAND_DISPLAY

# The plugins show the same data on every machine: the battery plugin of the
# repository is copied to the plugins of the user (they come first), with the
# place of the batteries moved to a fake one
FAKE=$WORK/power_supply
mkdir -p "$FAKE/BAT0" "$WORK/data/tiny-shell/plugins"
printf 'Battery\n' >"$FAKE/BAT0/type"
printf '67\n' >"$FAKE/BAT0/capacity"
printf 'Charging\n' >"$FAKE/BAT0/status"
cp -r data/tiny-shell/plugins/battery "$WORK/data/tiny-shell/plugins/"
sed -i "s|/sys/class/power_supply/|$FAKE/|" "$WORK/data/tiny-shell/plugins/battery/plugin.lua"
# The network plugin: two adapters made in a fake /sys, and `ip` and `nmcli`
# that answer the same everywhere (a Wi-Fi and a cable that is out)
NET=$WORK/net
for card in eth0 wlan0; do
    mkdir -p "$NET/$card/device"
    printf '1\n' >"$NET/$card/type"
    printf '0x1003\n' >"$NET/$card/flags"
done
mkdir -p "$NET/wlan0/wireless" "$WORK/bin" "$WORK/data/tiny-shell/plugins"
printf '0\n' >"$NET/eth0/carrier"
printf '1\n' >"$NET/wlan0/carrier"
printf 'Inter-| sta-|   Quality\n face | tus | link level noise\n wlan0: 0000   57.  -53.  -256\n' >"$WORK/wireless"
cat >"$WORK/bin/ip" <<'FAKE'
#!/bin/sh
case "$*" in
"-j addr")
    echo '[{"ifname":"eth0","addr_info":[]},{"ifname":"wlan0","addr_info":[{"family":"inet","local":"192.168.1.23","prefixlen":24},{"family":"inet6","local":"fd12:3456:789a::23","prefixlen":64}]}]' ;;
"-j route show default")
    echo '[{"dst":"default","dev":"wlan0","metric":600}]' ;;
esac
FAKE
cat >"$WORK/bin/nmcli" <<'FAKE'
#!/bin/sh
case "$*" in
*"DEVICE,TYPE,STATE,CONNECTION"*)
    echo 'eth0:ethernet:disconnected:'
    echo 'wlan0:wifi:connected:Home' ;;
*"PERMISSION,VALUE"*) ;;
*"NAME,TYPE"*)
    echo 'Home:802-11-wireless'
    echo 'Cafe Mimosa:802-11-wireless' ;;
*"IN-USE,SSID"*)
    echo '*:Home:82:5180 MHz:540 Mbit/s:WPA2:wlan0'
    echo ' :Cafe Mimosa:64:2437 MHz:130 Mbit/s:WPA2:wlan0'
    echo ' :Neighbours:41:2462 MHz:54 Mbit/s:WPA2:wlan0'
    echo ' :Library Guest:28:2412 MHz:54 Mbit/s::wlan0' ;;
*"radio wifi"*) echo enabled ;;
esac
FAKE
# The bluetooth plugin: a `bluetoothctl` that has no controller (the devices of
# this machine are never shown; the plugin is switched off in the other
# pictures); the picture of the plugin makes the flag file, and then it has a
# controller with three paired devices
BT_FLAG=$WORK/bluetooth-on
export BT_FLAG
cat >"$WORK/bin/bluetoothctl" <<'FAKE'
#!/bin/sh
[ -e "$BT_FLAG" ] || { echo 'No default controller available'; exit 0; }
case "$1" in
show) printf 'Controller 00:11:22:33:44:55 (public)\n\tName: laptop\n\tPowered: yes\n' ;;
devices)
    echo 'Device 00:11:22:00:00:01 Headphones'
    echo 'Device 00:11:22:00:00:02 Mouse'
    echo 'Device 00:11:22:00:00:03 Phone' ;;
info)
    case "$2" in
    *:01) printf 'Device %s (public)\n\tAlias: Headphones\n\tIcon: audio-headset\n\tPaired: yes\n\tConnected: yes\n\tBattery Percentage: 0x55 (85)\n' "$2" ;;
    *:02) printf 'Device %s (random)\n\tAlias: Mouse\n\tIcon: input-mouse\n\tPaired: yes\n\tConnected: yes\n\tBattery Percentage: 0x3c (60)\n' "$2" ;;
    *) printf 'Device %s (public)\n\tAlias: Phone\n\tIcon: phone\n\tPaired: yes\n\tConnected: no\n' "$2" ;;
    esac ;;
esac
FAKE
chmod +x "$WORK/bin/bluetoothctl"

# The volume plugin: a `pactl` that tells of the same sound everywhere
cat >"$WORK/bin/pactl" <<'FAKE'
#!/bin/sh
volume() {
    printf '"channel_map":"front-left,front-right","volume":{"front-left":{"value":%d},"front-right":{"value":%d}}' "$1" "$2"
}
case "$*" in
*info)
    echo '{"default_sink_name":"speakers","default_source_name":"microphone"}' ;;
*"list sinks")
    printf '[{"index":1,"name":"speakers","description":"Built-in Speakers","mute":false,%s},{"index":2,"name":"headset","description":"USB Headset","mute":false,%s}]\n' \
        "$(volume 29491 22938)" "$(volume 45875 45875)" ;;
*"list sources")
    printf '[{"index":3,"name":"microphone","description":"Built-in Microphone","mute":false,%s}]\n' \
        "$(volume 52429 52429)" ;;
*"list sink-inputs")
    printf '[{"index":4,"mute":false,%s,"properties":{"application.name":"Firefox"}},{"index":5,"mute":true,%s,"properties":{"application.name":"Music"}}]\n' \
        "$(volume 65536 65536)" "$(volume 36045 36045)" ;;
esac
FAKE
# The brightness plugin: a fake /sys, which has a backlight only for the
# pictures of the brightness (the others have none, whatever this machine has),
# and a fake busctl, so the real backlight is never changed
BACKLIGHT=$WORK/backlight
mkdir -p "$BACKLIGHT"
backlight_on() {
    mkdir -p "$BACKLIGHT/intel_backlight"
    printf 'raw\n' >"$BACKLIGHT/intel_backlight/type"
    printf '33600\n' >"$BACKLIGHT/intel_backlight/brightness"
    printf '48000\n' >"$BACKLIGHT/intel_backlight/max_brightness"
}
cat >"$WORK/bin/busctl" <<FAKE
#!/bin/sh
for v; do :; done
echo "\$v" >"$BACKLIGHT/intel_backlight/brightness"
FAKE
printf '#!/bin/sh\nexit 1\n' >"$WORK/bin/xbacklight"
chmod +x "$WORK/bin/ip" "$WORK/bin/nmcli" "$WORK/bin/pactl" "$WORK/bin/busctl" "$WORK/bin/xbacklight"
cp -r data/tiny-shell/plugins/brightness "$WORK/data/tiny-shell/plugins/"
sed -i "s|\"/sys/class/backlight/\"|\"$BACKLIGHT/\"|" \
    "$WORK/data/tiny-shell/plugins/brightness/sysfs.lua"
cp -r data/tiny-shell/plugins/network "$WORK/data/tiny-shell/plugins/"
sed -i -e "s|\"/sys/class/net/\"|\"$NET/\"|" -e "s|\"/proc/net/wireless\"|\"$WORK/wireless\"|" \
    "$WORK/data/tiny-shell/plugins/network/sys.lua"
export PATH="$WORK/bin:$PATH"

# The system monitor: a fake /proc whose counters move every second (the
# plugin shows the change between two looks), a loaded processor, 2/3 of the
# memory, a little swap and some traffic
PROC=$WORK/proc
mkdir -p "$PROC/net"
printf 'MemTotal: 16384000 kB\nMemAvailable: 5400000 kB\nSwapTotal: 4096000 kB\nSwapFree: 3700000 kB\n' >"$PROC/meminfo"
(
    tick=0
    while :; do
        tick=$((tick + 1))
        printf 'cpu  %d 0 %d %d 0 0 0 0 0 0\n' $((tick * 300)) $((tick * 100)) $((tick * 600)) >"$PROC/stat.new"
        printf 'Inter-|   Receive\n face |bytes packets errs drop fifo frame compressed multicast|Transmit\n  wlan0: %d 1 0 0 0 0 0 0 %d 1 0 0 0 0 0 0\n' \
            $((tick * 1800000)) $((tick * 240000)) >"$PROC/net/dev.new"
        mv "$PROC/stat.new" "$PROC/stat"
        mv "$PROC/net/dev.new" "$PROC/net/dev"
        sleep 1
    done
) >/dev/null 2>&1 &
PIDS="$PIDS $!"
sleep 1
cp -r data/tiny-shell/plugins/system-monitor "$WORK/data/tiny-shell/plugins/"
sed -i -e "s|\"/proc/\"|\"$PROC/\"|" -e "s|\"/sys/class/net/\"|\"$NET/\"|" \
    "$WORK/data/tiny-shell/plugins/system-monitor/linux.lua"

# the data of the user move, the system and the repository stay for the icons
export XDG_DATA_HOME="$WORK/data"

Xvfb "$DISPLAY" -screen 0 "${SIZE}x24" >/dev/null 2>&1 &
PIDS="$PIDS $!"
sleep 1

# session STYLE [PANEL [DOCK]]: start the shell with the style of the theme
# and the looks of the panel and the dock (auto, light or dark), and the
# terminal window
session() {
    printf '[theme]\nstyle = %s\n\n[panel]\nstyle = %s\n%s\n[dock]\nmode = on\nstyle = %s\nfavorites = %s\n' \
        "$1" "${2:-auto}" "$PANEL_EXTRA" "${3:-auto}" "$FAVORITES" >"$XDG_CONFIG_HOME/tiny-shell.ini"
    # Suspend and Hibernate in the menu, whatever this machine can do
    printf '[commands]\nsuspend = systemctl suspend\nhibernate = systemctl hibernate\n' \
        >>"$XDG_CONFIG_HOME/tiny-shell.ini"
    # more sections of the configuration, for the plugins
    printf '%s' "$EXTRA" >>"$XDG_CONFIG_HOME/tiny-shell.ini"
    # the bluetooth button (grey when there is no controller) is only in its own pictures
    [ -e "$BT_FLAG" ] || printf '\n[plugin.bluetooth]\nenabled = no\n' >>"$XDG_CONFIG_HOME/tiny-shell.ini"
    # no bus of this machine (but the ones of `SESSION_BUS` and `SYSTEM_BUS`): no items of logind in the menu, no status icons
    DBUS_SESSION_BUS_ADDRESS=${SESSION_BUS:-unix:path=/nonexistent} \
        DBUS_SYSTEM_BUS_ADDRESS=${SYSTEM_BUS:-unix:path=/nonexistent} build/tiny-shell &
    SHELL_PID=$!
    sleep 2
    case $TERMINAL in
    kitty)
        # the inner shell expands the version, so the quotes are right
        # shellcheck disable=SC2016
        kitty -o linux_display_server=x11 -o remember_window_size=no -o initial_window_width=80c \
            -o initial_window_height=22c -o background=#1e1f22 \
            -o foreground=#d8d8d8 -o font_size=11 -o hide_window_decorations=no \
            sh -c 'printf "$ tiny-shell --version\n$(build/tiny-shell --version)\n$ uname -sm\nLinux x86_64\n$ "; exec sh' \
            >/dev/null 2>&1 &
        ;;
    *)
        "$TERMINAL" >/dev/null 2>&1 &
        ;;
    esac
    APP_PIDS=$!
    sleep 3
}

# finish: end the session (the programs and the shell)
finish() {
    for pid in $APP_PIDS $SHELL_PID; do kill "$pid" 2>/dev/null || true; done
    sleep 1
}

# shoot NAME: a picture of the screen, small as a PNG with few colors
shoot() {
    import -window root "$WORK/shots/$1.png"
    convert "$WORK/shots/$1.png" -colors 160 -strip "PNG8:$OUT/$1.png"
    echo "$OUT/$1.png"
}

# crop NAME GEOMETRY: a part of the screen (WIDTHxHEIGHT+X+Y), like shoot
crop() {
    import -window root -crop "$2" +repage "$WORK/shots/$1.png"
    convert "$WORK/shots/$1.png" +dither -colors 64 -strip "PNG8:$OUT/$1.png"
    echo "$OUT/$1.png"
}

# The day: the light style with its wallpaper
session light
shoot desktop-day
xdotool mousemove 18 14 click 1
sleep 1
shoot menu
# the menu of the applications: the button after the logo (the first click
# closes the main menu), a group under the pointer
xdotool mousemove 80 14 click 1
sleep 1
xdotool click 1
sleep 1
xdotool mousemove 60 135
sleep 1
shoot applications
xdotool key Escape
# the calendar: a click on the clock (in the middle of the panel)
xdotool mousemove 720 14 click 1
sleep 1
crop calendar 340x375+550+0
xdotool key Escape
finish

# The notifications: the shell has a bus of its own and programs that send
# the notifications; the dialog of the clock shows them with the calendar
dbus-daemon --session --nofork --print-address=3 3>"$WORK/bus" >/dev/null 2>&1 &
PIDS="$PIDS $!"
sleep 1
SESSION_BUS=$(cat "$WORK/bus")
session light
notify() {
    DBUS_SESSION_BUS_ADDRESS=$SESSION_BUS gdbus call --session \
        --dest org.freedesktop.Notifications --object-path /org/freedesktop/Notifications \
        --method org.freedesktop.Notifications.Notify "$1" 0 "$2" "$3" "$4" "[]" "{}" 0 >/dev/null
}
notify Mail mail-unread Newsletter "This week in X11"
notify Mail mail-unread "Anna Nováková" "Are we still meeting at five?"
notify Mail mail-unread "Jan Dvořák" "The invoice is attached"
notify Updates software-update-available "3 updates are ready" "Open the software manager"
sleep 8
xdotool mousemove 720 14 click 1
sleep 1
crop notifications 760x456+340+0
xdotool key Escape
finish
unset SESSION_BUS

# The light theme with a dark panel and a dark dock, as they are set
session light dark dark
shoot desktop-mixed
finish

# The night: the dark style, the default
session dark
shoot desktop-night
xdotool key super
sleep 2
shoot launcher
xdotool key Escape
sleep 1

tiny-fonts >/dev/null 2>&1 &
FONTS=$!
sleep 2
shoot fonts
xdotool key ctrl+q
sleep 1
# (the plugins of the repository: neither the patched copies nor the ones of
# the user who runs this; and the bluetooth plugin is on, as it is by default:
# the sessions above switched it off)
sed -i '/^\[plugin.bluetooth\]$/,/^$/d' "$XDG_CONFIG_HOME/tiny-shell.ini"
XDG_DATA_HOME="$WORK/settings-data" \
    XDG_DATA_DIRS="$ROOT/data:/usr/local/share:/usr/share" \
    tiny-settings >/dev/null 2>&1 &
SETTINGS=$!
sleep 2
shoot settings
# Ctrl+Page Down goes through the sections: the fifth is Keyboard, the tenth
# Plugins
xdotool key ctrl+Next ctrl+Next ctrl+Next ctrl+Next
sleep 1
crop settings-keyboard 555x741+447+96
xdotool key ctrl+Next ctrl+Next ctrl+Next ctrl+Next ctrl+Next
sleep 1
crop settings-plugins 555x741+447+96
xdotool key Escape
sleep 1
APP_PIDS="$APP_PIDS $FONTS $SETTINGS"

# Alt+Tab with several applications
tiny-fonts >/dev/null 2>&1 &
APP_PIDS="$APP_PIDS $!"
sleep 1
tiny-about >/dev/null 2>&1 &
APP_PIDS="$APP_PIDS $!"
sleep 2
xdotool keydown alt key Tab
sleep 1
xdotool key Tab
sleep 1
shoot switcher
xdotool keyup alt
finish

# The plugins: the right end of the panel with the window of a click. The
# plugin is alone in the panel, without the clock, so the picture does not
# depend on the day.
PANEL_EXTRA='clock_format ='

# plugin_shots NAME GEOMETRY: the button and its window, in the light and the
# dark style. EXTRA (set by the caller) is the configuration of the plugins.
plugin_shots() {
    for style in light dark; do
        session $style
        xdotool mousemove "${3:-1395}" 14 click 1
        sleep 2
        crop "plugin-$1-$style" "$2"
        finish
    done
}

EXTRA='
[plugin.network]
enabled = no

[plugin.volume]
enabled = no

[plugin.battery]
percent = yes
'
plugin_shots battery 300x114+1140+0

EXTRA='
[plugin.battery]
enabled = no

[plugin.volume]
enabled = no
'
plugin_shots network 360x606+1080+0 1425

# The bluetooth plugin: a controller that is on, with a headset and a mouse
# connected and a phone that is paired
: >"$BT_FLAG"
EXTRA='
[plugin.network]
enabled = no

[plugin.battery]
enabled = no

[plugin.volume]
enabled = no
'
plugin_shots bluetooth 360x256+1080+0 1425
rm -f "$BT_FLAG"

# The removable media plugin (its icons are in the dock): a bus of its own with
# a UDisks that tells of two sticks (needs python3 with dbus-python and PyGObject; without it the
# pictures are not made)
if python3 -c 'import dbus, gi' 2>/dev/null; then
    dbus-daemon --session --nofork --print-address=3 3>"$WORK/system-bus" >/dev/null 2>&1 &
    PIDS="$PIDS $!"
    sleep 1
    SYSTEM_BUS=$(cat "$WORK/system-bus")
    DBUS_SYSTEM_BUS_ADDRESS=$SYSTEM_BUS python3 tools/fake_udisks.py &
    PIDS="$PIDS $!"
    sleep 1
    EXTRA='
[plugin.network]
enabled = no

[plugin.battery]
enabled = no

[plugin.volume]
enabled = no
'
    # the icons are in the dock: the right button on the first stick opens its menu
    for style in light dark; do
        session $style
        xdotool mousemove 803 866 click 3
        sleep 2
        crop "plugin-removable-media-$style" 560x240+440+660
        finish
    done
    SYSTEM_BUS=
else
    echo "python3 with dbus-python is needed for the pictures of the removable media plugin, left out" >&2
fi

EXTRA='
[plugin.network]
enabled = no

[plugin.battery]
enabled = no

[plugin.volume]
enabled = no

[plugin.system-monitor]
enabled = yes
'
plugin_shots system-monitor 510x240+930+0 1135

# The weather plugin: a `curl` that answers the same everywhere (Prague, a
# cloudy day, and fixed dates so that the names of the days do not change)
cat >"$WORK/bin/curl" <<'FAKE'
#!/bin/sh
case "$*" in
*geocoding*)
    echo '{"results":[{"name":"Prague","latitude":50.08,"longitude":14.44}]}' ;;
*)
    echo '{"current":{"temperature_2m":7.4,"apparent_temperature":4.9,"relative_humidity_2m":81,"precipitation":0.2,"weather_code":3,"pressure_msl":1014.6,"wind_speed_10m":13.2,"is_day":1},"daily":{"time":["2026-12-01","2026-12-02","2026-12-03","2026-12-04","2026-12-05","2026-12-06"],"weather_code":[3,61,63,2,0,1],"temperature_2m_max":[8.1,9.4,6.2,5.0,3.8,4.6],"temperature_2m_min":[2.3,4.8,3.1,0.4,-1.9,-0.6]}}' ;;
esac
FAKE
chmod +x "$WORK/bin/curl"

EXTRA='
[plugin.network]
enabled = no

[plugin.battery]
enabled = no

[plugin.volume]
enabled = no

[plugin.weather]
enabled = yes
location = Prague
'
plugin_shots weather 360x490+1080+0 1425

EXTRA='
[plugin.network]
enabled = no

[plugin.battery]
enabled = no
'
plugin_shots volume 400x590+1040+0 1425

# The brightness: the icon and its slider, and what the key shows
backlight_on
EXTRA='
[plugin.network]
enabled = no

[plugin.battery]
enabled = no

[plugin.volume]
enabled = no
'
plugin_shots brightness 300x290+1140+0 1425
for style in light dark; do
    printf '33600\n' >"$BACKLIGHT/intel_backlight/brightness"
    session $style
    xdotool key XF86MonBrightnessUp
    sleep 1
    crop "osd-brightness-$style" 600x130+420+700
    finish
done
rm -r "$BACKLIGHT/intel_backlight"

# The theme plugin has no window: the button in the panel shows the style (the
# moon in the dark one, the sun in the light one, the half circle in auto)
EXTRA='
[plugin.network]
enabled = no

[plugin.battery]
enabled = no

[plugin.volume]
enabled = no

[plugin.theme]
enabled = yes
'
for style in light dark auto; do
    session $style
    crop "plugin-theme-$style" 200x30+1240+0
    finish
done

# the volume plugin on again, after the sections above switched it off
EXTRA='
[plugin.network]
enabled = no

[plugin.battery]
enabled = no
'

# the on-screen display that the wheel over the volume shows
for style in light dark; do
    session $style
    xdotool mousemove 1425 14 click 4
    sleep 1
    crop "osd-volume-$style" 600x130+420+700
    finish
done
