# Writing plugins

A plugin adds something to the panel of tiny-shell, in Lua. This page is the
reference of what a plugin can do, and two small plugins to start from. How the
user installs and switches plugins is in [Plugins](../plugins.md).

The interface has a **level**, now 1 (`tiny.api`). A plugin says which level it
needs (`api` in `plugin.ini`); a shell that has an older level does not run it.

## A plugin is a directory

```
~/.local/share/tiny-shell/plugins/weather/
    plugin.ini      the name, the version and the settings
    plugin.lua      the code
    util.lua        anything else you load with require("util")
```

The name of the directory is the **id** of the plugin: lowercase letters, digits,
`-` and `_`. The user's directory is `$XDG_DATA_HOME/tiny-shell/plugins`, the
system ones are `tiny-shell/plugins` in the `$XDG_DATA_DIRS` (and in
`/usr/local/share`); a plugin of the user replaces a system one with the same id.
The plugins that come with tiny-shell are in `data/tiny-shell/plugins/`, the two
examples below in `examples/plugins/`.

### plugin.ini

```ini
[plugin]
; shown in the list
name = Weather
description = The weather and the forecast
; compared as numbers: 1.10 is newer than 1.9
version = 1.2
author = A Name
url = https://example.org/weather
; the level of the interface that it needs
api = 1
; does it run before the user chooses? (default no)
enabled = no
; `status`: its widgets are with the status icons at the edge of the panel
;group = status
; the settings, in the order of the dialog
settings = location;units

[setting.location]
type = text
label = Location
note = The name of a town, for example Prague
default = Prague

[setting.units]
type = choice
label = Units
choices = metric=Celsius;imperial=Fahrenheit
default = metric
```

A comment is a whole line that starts with `;` or `#`; a comment after a value
would be a part of the value (as in the ini file of the shell).

A setting is one of four types. The `default` is used until the user sets it;
a value that is not valid (not one of the choices, out of the range) is ignored
and the default is used.

| `type` | The user sees | Extra keys | In Lua |
| ------ | ------------- | ---------- | ------ |
| `bool` | Yes or No | | a boolean (`no` when no default) |
| `choice` | one of the values | `choices = value=Label;value2=Label2` | the text of the value |
| `text` | a line to type | | a string |
| `number` | a number to type | `min`, `max` | a number |

`tiny-settings` builds the dialog from this, so a plugin does not draw one; a plugin
that has no `settings` can only be switched on and off. A broken `plugin.ini`
does not stop the shell: the plugin is listed as broken with the reason.

## The module `tiny`

The module is the global `tiny` when `plugin.lua` runs. Every plugin has its own
Lua state, so globals are not shared between plugins.

| | |
| --- | --- |
| `tiny.api` | the level of the interface, 1 |
| `tiny.version` | the version of tiny-shell |
| `tiny.platform` | `"linux"`, `"freebsd"`, `"openbsd"`, `"netbsd"`, `"dragonfly"`, `"macos"` or `"unknown"` |
| `tiny.plugin` | a table with `id`, `name`, `version` and `dir` of this plugin |
| `tiny.setting(key)` | the value of a setting, typed as in the table above, or `nil` for a key that is not in `plugin.ini` |
| `tiny.config(section, key)` | what the configuration files of the shell say (`tiny.config("theme", "style")`), as text, or `nil` when the key is not set. Read only. |
| `tiny.theme()` | `"dark"` or `"light"`, the theme in use |
| `tiny.theme_mode()` | `"auto"` while the style follows the time of day (`[theme] style = auto`), else the style, `"dark"` or `"light"` |
| `tiny.set_theme(style)` | changes the colors of the shell to `"dark"` or `"light"` at once (the panel, the dock, the title bars, the wallpaper that follows the style and the programs that follow the settings of the shell); `tiny.theme()` gives the new one when it returns. `"auto"` makes the style follow the time of day by the times of `[theme] light_from` and `light_to` (the style that fits now is set at once); `"dark"` and `"light"` stop that following. Any other value is an error. It lasts until the shell is restarted, `[theme] style` is what stays. |
| `tiny.has_icon(name)` | `true` when the shell has the symbolic icon (see Icons below), so a plugin can use another one when a theme lacks it |
| `tiny.on_config(fn)` | `fn()` is called when the shell read its configuration again and something changed: a setting of this plugin, or any other key. `nil` removes it. See below. |
| `tiny.log(...)` | writes a line to the standard error of the shell, with the name of the plugin. `print` does the same. |
| `tiny.after(ms, fn)` | calls `fn()` once after `ms` milliseconds (10 at least); returns a timer with `:cancel()` |
| `tiny.every(ms, fn)` | calls `fn()` every `ms` milliseconds; returns a timer |
| `tiny.exec(argv, fn[, options])` | runs a program in the background, then calls `fn(result)`. See below. |
| `tiny.watch(argv, fn[, on_end])` | runs a program that goes on, a monitor, and calls `fn(line)` for every line; returns it with `:stop()`, or `nil, error`. See below. |
| `tiny.launch(argv)` | starts a program that is left running; returns `true`, or `false, error` |
| `tiny.read_file(path[, max])` | the content of a file (at most `max` bytes, 1 MiB by default), or `nil, error`. Works for the files of `/proc` and `/sys` too. |
| `tiny.list_dir(path)` | the names in a directory, sorted, or `nil, error` |
| `tiny.which(name)` | the path of a program that is in `PATH`, or `nil` |
| `tiny.json.decode(text)` | a Lua value from JSON, or `nil, error`; JSON `null` is `tiny.json.null` |
| `tiny.dbus.system()`, `tiny.dbus.session()` | a bus: calls, properties, signals and objects, see D-Bus below; `nil` and the reason when there is none |
| `tiny.panel.label{...}`, `tiny.panel.button{...}` | a widget in the panel, see below |
| `tiny.dock.button{...}` | an icon in the dock, see Icons in the dock below |
| `tiny.osd{...}` | shows a level at the bottom of the screen for a moment, see below |
| `tiny.can_sleep(action)`, `tiny.sleep(action)` | whether the computer can `"suspend"` or `"hibernate"`, and doing it: the screen is locked first, like with the item of the main menu. `tiny.sleep` returns `false` when the computer can't. |
| `tiny.on_key(name, fn)` | takes a special key of the keyboard: `fn(repeat)` is called when it is pressed (`repeat`: it is held). `nil` gives it back. See below. |
| `require(name)` | loads `name.lua` from the directory of the plugin (`require("lib.util")` is `lib/util.lua`); only there |

`os.time`, `os.date`, `os.clock`, `os.getenv`, `os.difftime`, `string`, `table`,
`math`, `utf8` and `coroutine` are there. There is no `io`, no `package`, no
`dofile` and no `os.execute`: a plugin reads files and starts programs through
`tiny`. This keeps one way to do each thing; it is **not a sandbox**, because
`tiny.exec` runs any program, so a plugin is as trusted as any program of the user.

### Programs: `tiny.exec`

The shell never waits for a plugin. `tiny.exec` starts the program, returns at
once and calls the function later, from the loop of the shell:

```lua
tiny.exec({"sysctl", "-n", "hw.acpi.battery.life"}, function(result)
    if result.ok then
        tiny.log("charge", tonumber(result.stdout))
    end
end)
```

`argv` is a list of strings, with the program first (it is searched in `PATH`).
There is **no shell**: the arguments are not interpreted, so `"*"` and `"$HOME"`
mean what they say. The standard input of the program is empty (see `stdin`
below) and its standard error is discarded. `result` is a table:

| Field | |
| ----- | - |
| `ok` | `true` when the program ended with the status 0 |
| `status` | the exit status, `-1` when a signal ended it or it did not start |
| `stdout` | what it wrote (at most 1 MiB) |
| `truncated` | `true` when it wrote more |
| `timed_out` | `true` when it did not end in 30 seconds and was killed |
| `error` | why it did not start (`No such file or directory`), only then |

`options` is a table: `{timeout = 5000}` changes the time in milliseconds, and
`{stdin = "text"}` is what the program reads from its standard input (4096 bytes
at most). Give a password this way: on the command line every user of the system
sees it in `ps`. A program that can't be started is reported the same way, later (`ok = false` and
`error`), so the function is never called while the plugin is still in the
call that asked for it. The programs of a plugin that is stopped are killed.

### Monitors: `tiny.watch`

Where a program tells of changes (`pactl subscribe`, `udevadm monitor`), a
plugin does not have to ask again and again:

```lua
local monitor, why = tiny.watch({"udevadm", "monitor", "--udev"}, function(line)
    tiny.log("device", line)
end, function()
    tiny.log("the monitor ended")
end)
```

The arguments are those of `tiny.exec`, without `options`: there is no time
limit and the standard input is empty. `fn(line)` gets every line without its
end; a line longer than 4096 bytes is dropped. The program runs until it ends
(then `on_end()` is called), `monitor:stop()` or the end of the plugin kills
it; one that closes its output is killed too. A program that can't be started
is told at once (`nil` and the reason). It must not keep its lines in a buffer
when it writes to a pipe.

A burst of lines is common: note that something changed and look a moment
later (`notice` in the volume plugin). And mind that the programs that the
plugin runs itself may show up in the monitor.

### Widgets of the panel

```lua
local label = tiny.panel.label{text = "12:00", sample = "00:00 AM"}
local button = tiny.panel.button{
    icon = "battery-good", text = "85%", sample = "100%",
    on_click = function() ... end,
    on_scroll = function(step) ... end,
}
```

| | |
| --- | --- |
| `text` | what it shows |
| `sample` | the longest text that it will show. The panel gives the widget the width of the wider of `text` and `sample`, so the other widgets do not move when the text changes. A longer text is cut. The text is a caption (0.818 times the font of the panel, see the [guidelines](ui-guidelines.md)), so it does not outshout the clock. |
| `icon` | the name of a symbolic icon that is drawn before the text in the color of the text, see Icons below. The widget keeps room for an icon when it is made with one, so changing it later does not move the others. |
| `icon_under` | an icon that is drawn first and dimmed, see Icons below |
| `on_click` | a function called on a click (a button only) |
| `on_scroll` | a function called for every step of the wheel over the button, with `1` for up and `-1` for down, also while the window of the button is open (a button only) |
| `w:set_text(text)` | changes the text |
| `w:text()` | the text now |
| `w:set_icon(name, under)` | changes the icons; `nil` for none. Only for a widget that was made with an `icon` (it may be `""`), because only then the widget has room for it; else it is an error |
| `w:set_visible(bool)` | hides and shows it; a hidden widget takes no place, the others move |
| `w:on_click(fn)` | replaces the function of the click (a button only) |
| `w:on_scroll(fn)` | replaces the function of the wheel; `nil` removes it (a button only) |
| `w:popup(window)` | opens a window under the widget, see Windows below |
| `w:popup_open()` | `true` while the window of this widget is open |
| `w:close_popup()` | closes it |
| `w:destroy()` | takes it out of the panel; also from its own click |

The widgets are at the right of the panel. Those of the plugins with
`group = status` are at the edge, then the layout of the keyboard, then the
widgets of the other plugins. In each of the two groups the plugins are in the
order of `[panel] order`, and the ones that are not listed follow (battery,
volume, network, bluetooth, brightness, theme, then by their ids). The widgets
of one plugin are in the order of the calls: the first one is the nearest to the
edge (a plugin that makes several widgets makes the one that should be the
leftmost last). It does not matter when a widget is made. When the panel is full,
the widgets of the other plugins are left out, the last one first; status
widgets always stay.

They follow the theme. A plugin can make widgets when it runs and later, from a
timer or a program that ended. When there is no panel the plugins are not
started.

### Icons in the dock

```lua
local stick = tiny.dock.button{
    icon = "drive-removable-media", title = "Flash drive", marked = true,
    on_click = function() ... end,
    menu = {
        {text = "Flash drive"},                  -- only tells something
        {text = "Open", on_click = function() ... end},
    },
}
stick:set{marked = false, menu = {...}}
stick:destroy()
```

The icon is in the dock after the applications, in the order of the calls. The
dock is in the shell, not in the plugin, so a plugin that needs it has to say
so: the call is an error when there is no dock.

| | |
| --- | --- |
| `icon` | the name of a symbolic icon, see Icons below |
| `title` | the name of the thing; kept for a tooltip of the dock, which is not there yet |
| `marked` | `true` puts a dot under the icon, as the dot of a running application |
| `menu` | a list of the items of the menu that the right button opens: `{text = ..., on_click = ...}`, at most 12; an item without `on_click` only tells something, a click on it closes the menu. The text is cut to 48 characters. |
| `on_click` | a function called on a click of the left button |
| `w:set{...}` | changes any of `icon`, `title`, `marked` and `menu` at once; what is not in the table stays as it was. The dock is made again only when something changed. |
| `w:on_click(fn)` | replaces the function of the click |
| `w:destroy()` | takes the icon out of the dock; also from its own click |

The icons of a plugin that is stopped are taken out of the dock.

### Icons

The names are the symbolic icons of the shell: the files
`share/tiny-shell/icons/white/<name>-symbolic.svg` (`data/tiny-shell/icons` in
the repository), without `-symbolic.svg`. They follow the names of freedesktop.org
that GNOME uses, so `battery-good`, `weather-clear`, `network-wireless-signal-ok`,
`audio-volume-medium`, `bluetooth-active`, `cpu`, `memory` and the like are there.
An icon that does not exist is not drawn.

A level (the battery, the signal of the wifi, the volume) is a symbol that is
drawn whole and dimmed, and the part that is full over it. The icons are made
for it: `battery-full` under `battery-good`, `network-wireless-signal-excellent`
under `network-wireless-signal-ok`, `audio-volume-high` under `audio-volume-low`.
Give the full symbol as `icon_under` and the level as `icon`; for "no signal" give
only `icon_under`. The batteries that charge have their own icons with the bolt:
`battery-full-charging`, `battery-good-charging`, `battery-low-charging` and
`battery-empty-charging`; they need no `icon_under`. The battery of the shell
is one icon only (the level is the name), because a dimmed second battery over
the first one is a noise in a small panel; a signal of a network is a better
case for two icons, it is seen at once how much of it is missing.

### Windows

A click on a button can open a window with the details, like the weather of GNOME
Shell does. It opens under the widget, inside of the panel, and a click anywhere
else closes it, so does Escape. Every field is optional.

```lua
button:popup{
    icon = "weather-clear",          -- a big icon at the left of the header
    title = "Prague",
    subtitle = "Clear sky",          -- under the title, dimmed
    value = "9°C",                   -- big, at the right
    sections = {
        {heading = "Today", rows = {
            {label = "Wind", value = "16 km/h"},
            {icon = "weather-showers", label = "Friday", value = "3° / 8°"},
        }},
    },
}
```

A section has a `heading`, `rows` and `faders` (see below); a row has a `label` at the left, a `value`
at the right and an `icon` (the label of the rows of a section moves right when one
of them has an icon). There are at most 8 sections of 40 rows and 24 faders. Calling `popup`
again changes the window that is open. It also opens it, takes the keyboard focus
and puts the window over the others, so a plugin that wants to show a late answer
asks `w:popup_open()` first and calls `popup` only when it is `true`. A button
with text but without an icon has the text in the middle; a label has it at the left.

**Faders.** A section can have `faders`, the controls of a mixer. They stand
side by side in columns (and in more lines when the window is too narrow), above
the rows of the section. A column has the name, a vertical slider with the level,
the value in percent, a horizontal slider of the balance and a button that
mutes:

```lua
{heading = "Volume", faders = {
    {id = "speakers", label = "Output", level = 0.6, muted = false,
     balance = 0,                        -- -1 left, 0 the middle, 1 right
     on_level = function(level) end,     -- 0 to 1
     on_balance = function(balance) end, -- -1 to 1
     on_mute = function(muted) end},     -- true when it is to be muted
}}
```

| Field | |
| ----- | - |
| `label`, `id` | the name over the slider; `id` tells the columns apart when the window is shown again |
| `tooltip` | said in a small window while the pointer (or the keyboard) is on the name, for example the full name of the device |
| `on_label` | called on a click on the name, which then has an arrow down; for example to show a list of devices in the next section |
| `level` | from 0 to 1; a higher one is shown as full, with its number, and a step down on its slider brings it to 1 or less |
| `balance` | there is a slider of the balance only with this field |
| `divider` | a line parts the column from the one before it, as between two groups of controls |
| `muted`, `dim` | the state of the button; `dim` shows the column weaker and nothing happens on it |
| `icon`, `muted_icon` | the icons of the mute button, a speaker by default; without a `muted_icon` of its own, the `icon` is struck through |
| `on_level`, `on_balance`, `on_mute` | called with the new value; a control without a function can't be used (there is no button without `on_mute`) |

The sliders are dragged, turned by the wheel over them (5 % a step, the balance
10 %) and used with the keyboard: Tab goes from control to control, Up and Down
move a level, Left and Right a balance (or go to the fader beside), Home and End
are the full and the empty level (Home the middle of the balance), `m` or Space
on the button mute. Every change calls the function at once, also many times in
a drag, so a plugin that runs a program for it should not start a second one
before the first has ended. While a slider is held, a `popup` that the plugin
calls does not move it.

A row can have a `badge`, a small icon that is drawn before the `value` (a
lock for a network that has a password). A row with `marked = true` is the one
in use of a list: it is lit and has a bar at the left.

**A header that keeps its width.** `value_samples` of the window is a list of
other values that the big `value` of the header will have, for example
`{"100%", "Muted"}`; there is room for the widest, so the window does not change
its width with the value.

**Rows that do something.** A row with `on_click` is lit under the pointer and
when the arrow keys (or Tab) come to it; a click or Return calls the function. A
window is not closed by a click on a row: close it with `w:close_popup()` when
the plugin wants to. A row with `dim = true` is shown weaker and nothing
happens on it.

```lua
{icon = "network-wireless-signal-good", label = "Home", value = "WPA2",
 on_click = function() connect("Home") end}
```

**A field to type in.** A row with `entry = true` has a field instead of the
`value`; its `label` says what to type. The field has the keys as soon as the
window opens (the arrows leave it), `secret = true` shows dots, and Return calls
`on_submit(text)`. The text is wiped when the window closes. A window has one
field at most.

```lua
{label = "Password", entry = true, secret = true, id = "password",
 on_submit = function(text) connect("Home", text) end}
```

**Showing the window again.** When a plugin calls `popup` while the window is
open (an answer that came late), the window keeps what the user was doing: the
scrolling, the row that is lit and the text in the field. It knows a row by its
`id`, or by the `label` when there is no `id`; so give a row that can move in the
list the same `id` every time.

**A window that is too high** (a long list) is as high as the screen has room
for and is scrolled by the wheel, Page Up and Page Down, and by the arrows that
move the lit row; a thin bar at the right shows where it is.

### The on-screen display

`tiny.osd` shows a pill at the bottom of the screen of the panel, above the
dock, like GNOME does for the volume and the brightness. It takes neither the
keyboard nor the pointer and goes away by itself; the next call changes what it
shows and starts its time again.

```lua
tiny.osd{
    icon = "audio-volume-medium",
    icon_under = "audio-volume-high",   -- optional, drawn dimmed under it
    level = 0.45,                       -- the bar, from 0 to 1
    text = "45 %",
    time = 1500,                        -- milliseconds (100 to 10000)
}
```

Every field is optional: without `level` there is no bar. Show it as an answer
to something that the user did (the wheel, a key), not for every change that the
plugin sees.

### D-Bus

`tiny.dbus.system()` and `tiny.dbus.session()` give the system bus or the bus of
the session (UPower, NetworkManager and bluez are on the first, MPRIS players on
the second), or `nil` and the reason: the build has no D-Bus, the computer has no
bus (an embedded system), or it can't be reached. A plugin that can do its work
without a bus does it (`nmcli`, `bluetoothctl`, files, `tiny.exec`) when it
gets `nil`. Nothing connects until a plugin asks, the plugins share the
connection, and it is closed when the last of them stops.

```lua
local bus, why = tiny.dbus.system()
if not bus then
    tiny.log("no bus: " .. why)
    return
end

bus:call({dest = "org.freedesktop.UPower", path = "/org/freedesktop/UPower",
          interface = "org.freedesktop.UPower", member = "GetDisplayDevice"},
         function(r)
    if r.ok then show(r.values[1]) else tiny.log(r.error, r.message) end
end)
```

Nothing waits: every function returns at once and the function that you give is
called later from the loop of the shell (never from inside of the call that asked
for it), as `tiny.exec` does.

| | |
| --- | --- |
| `bus:call(spec, fn)` | Calls a method. `spec` has `dest` (the name on the bus), `path`, `interface`, `member`, and optionally `signature` and `args` (see below) and `timeout` in milliseconds (25 seconds by default, 10 minutes at most). `fn(result)` gets `result.ok`, and the `values` that the method returned, or the `error` (the name of the D-Bus error, also `org.freedesktop.DBus.Error.NoReply` after the timeout and `org.freedesktop.DBus.Error.Disconnected` when the bus is lost) and its `message`. |
| `bus:get_property(dest, path, interface, name, fn)` | Reads a property. `fn(result)` gets `result.ok` and `result.value`, or the `error` and `message`. |
| `bus:subscribe(spec, fn)` | Follows signals. `spec` has `sender`, `path`, `interface`, `member`, `arg0`; at least one of the first three is needed. A signal of a name (`org.mpris.MediaPlayer2.vlc`) is taken from its owner only. `fn(signal)` gets `sender`, `path`, `interface`, `member` and `values`. Returns a handle with `:cancel()`. |
| `bus:export(path, fn)` | Answers the calls that others make to the object at `path` (an agent that the bus asks, as the secret agent of NetworkManager or the pairing agent of bluez). `fn(request)` gets `sender`, `path`, `interface`, `member` and `values`, and answers with `request:reply(signature, values)` or `request:fail(name, text)` (they return `true`, or `false` and the reason when it was answered already or is too late) now, or later (when the user has typed a password), for two minutes. Returns a handle with `:cancel()`. |
| `tiny.dbus.variant(signature, value)` | A value of a variant for `args`. |

**What a plugin gets.** The values of a message are Lua values: a number for the
numbers (a 64 bit number above the range of Lua is a float), `true` or `false`,
a string for the texts and the paths, a table for an array (`1, 2, ...`) and a
structure, a table by the keys for `a{..}`, and a string for an array of bytes
(`ay`). A variant is its value; its type is lost. A file descriptor is `nil`.
`values` is a table of the values of the message in order.

**What a plugin sends.** The D-Bus has types and Lua has not, so the types are
told in `signature`, the signature of the arguments as D-Bus writes it, and `args`
is a table with a value for every complete type of it:

```lua
bus:call({dest = "org.freedesktop.NetworkManager", path = "...", interface = "...",
          member = "Do", signature = "sa{sv}(iy)ay",
          args = {"text", {key = tiny.dbus.variant("u", 7)}, {-1, 2}, "bytes"}}, fn)
```

`y n q i u x t` are whole numbers in their range (`t` up to 2^63 - 1), `d` a number, `b` true or
false, `s` a text, `o` a path, `g` a signature, `v` a `tiny.dbus.variant`, `a` a
table (a text for `ay`), `a{..}` a table of its keys, `(..)` a table of its
members. A value that does not fit raises an error that tells which one.
`h` (a file descriptor) is not supported. Names that are not valid are an error
too: nothing wrong goes to the bus.

**Ending.** The calls, subscriptions and objects of a plugin end when it stops;
the functions are not called after that. When the connection is lost the calls
that wait get `org.freedesktop.DBus.Error.Disconnected` (also when the function
of the first of them asks for a new bus), and the subscriptions and objects are
gone; `bus:subscribe` and `bus:export` of the lost bus are an error, and a plugin
that wants them again asks `tiny.dbus.system()` again, which makes a new
connection. Only the calls are told about the loss: a plugin that only follows
signals finds out when a call of it fails (read a property now and then). The limits: 256 calls that wait, 64 signals, 16 objects (an object
of another plugin is not taken: `bus:export` of its path is an error), 32 calls
of others that wait for an answer (more get the error `LimitsExceeded`), and a
call that the plugin does not answer in two minutes is forgotten.

**Who calls.** Any program of the bus may call the objects of a plugin, on the
session bus any program of the user, on the system bus what the policy of the bus
allows. A plugin that does something for a call (sets a password, pairs a
device) checks the `sender` first: ask the bus who owns the name that it expects
(`GetNameOwner` of `org.freedesktop.DBus`) and answer that one only.

### Special keys

```lua
local ok, why = tiny.on_key("XF86AudioRaiseVolume", function()
    louder()
end)
```

`tiny.on_key` takes one of the special keys of a keyboard: the volume, the
brightness, the media, the programs. The name is an XF86 keysym (the list is in
`X11/XF86keysym.h` without `XF86XK_`, or `xev` tells the name of a key), such
as `XF86AudioRaiseVolume`, `XF86AudioMute`, `XF86MonBrightnessUp`; any other
name is an error, so a plugin can't take a key that types or a shortcut of the
shell. The key is taken without a modifier (Num Lock and Caps Lock do not
matter) wherever the focus is, and `fn` is called on every press, also on the
repeats while the key is held: then its argument is `true`. A key that switches
something (mute) ignores the repeats, or a held key would switch it on and off.

It returns `true`, or `false` and the reason when the key can't be taken:
another program has it (`xbindkeys`, the daemon of a desktop), another plugin
has it, the shell can't take keys, or the X library of the system does not
know an XF86 name that is newer than it. A key that the keyboard does not have is
taken when a keyboard with it comes. Calling `tiny.on_key` again with the same
name changes only the function; `tiny.on_key(name, nil)` gives the key back.
The keys of a plugin that stops are given back.

Take the keys that the plugin is about (the volume plugin takes the keys of the
volume) and let the user say no in a setting: the system may do the same on its
own (the kernel of OpenBSD changes the volume and the brightness, the firmware
of many laptops the brightness), and then the plugin would only show what
changed.

### Settings that change

`tiny.setting()` always gives the value now. A plugin that wants to react when the
user changes something calls `tiny.on_config(fn)`:

- **With `tiny.on_config`** the plugin goes on running and `fn` is called when the
  shell read its configuration again and a setting of this plugin or any key of the
  shell changed (so also when the theme changed). It is also called for keys
  that are not yours; compare what you care about.
- **Without it** the plugin is stopped and started again when one of its own
  settings changes. Its widgets keep their place in the panel.

When a plugin is switched on or off, a new one is installed or `[panel] order`
changes, every plugin is stopped and started again.

### Errors and limits

An error in `plugin.lua` stops that plugin (it is logged and listed as not
started); an error in a function that a timer, a program or a click calls is
logged, and the plugin goes on. A function that runs for more than two seconds
is stopped with an error: wait with `tiny.after`, `tiny.every` and `tiny.exec`
instead of a loop. Lua is not given a limit of memory.

## A plugin without a widget

`examples/plugins/hello-hidden/` shows nothing in the panel. It logs a greeting
every few seconds and has three settings, so it is a good place to try what the
settings do and what the shell tells the plugin.

```ini
[plugin]
name = Hello, hidden
description = Logs a greeting every few seconds. A plugin without a widget.
version = 1.0
author = Your Name
api = 1
enabled = no
settings = greeting;seconds;shout

[setting.greeting]
type = text
label = Greeting
note = What the plugin says
default = Hello

[setting.seconds]
type = number
label = Seconds between the greetings
min = 1
max = 3600
default = 10

[setting.shout]
type = bool
label = Say it loud
default = no
```

```lua
local timer

local function greet()
    local text = tiny.setting("greeting")
    if tiny.setting("shout") then
        text = text:upper() .. "!"
    end
    tiny.log(text, "(theme: " .. tiny.theme() .. ")")
end

local function start()
    if timer then
        timer:cancel()
    end
    timer = tiny.every(tiny.setting("seconds") * 1000, greet)
end

-- called when the user changes a setting (or the shell one of its own)
tiny.on_config(start)

tiny.log("started, version " .. tiny.plugin.version .. " of " .. tiny.plugin.name)
greet()
start()
```

## A plugin with a widget

`examples/plugins/hello-panel/` puts a button with an icon in the panel that counts the clicks and opens a window with the last one.

```lua
local clicks = 0
local button

local function shown()
    local text = tiny.setting("text")
    if clicks > 0 then
        if tiny.setting("format") == "time" then
            text = text .. " " .. os.date("%H:%M:%S")
        else
            text = text .. " " .. clicks
        end
    end
    return text
end

-- `sample` is the longest text of the button: the panel gives it that much
-- room, so the other widgets do not move when the text changes. `icon` is
-- a symbolic icon of the shell (the list is in data/tiny-shell/icons).
button = tiny.panel.button{
    text = shown(),
    sample = "A long greeting 00:00:00",
    icon = "emblem-shared",
    on_click = function()
        clicks = clicks + 1
        button:set_text(shown())
        -- the window under the button: a header and lines of details
        button:popup{
            icon = "emblem-shared",
            title = "Hello, panel",
            subtitle = "A plugin that counts clicks",
            value = tostring(clicks),
            sections = {
                {heading = "The last click", rows = {
                    {label = "Time", value = os.date("%H:%M:%S")},
                    {label = "Clicks so far", value = tostring(clicks)},
                }},
            },
        }
    end,
}

tiny.on_config(function()
    button:set_text(shown())
end)
```

A click on the button changes the text and opens a window under it. Its
`plugin.ini` has two settings, `text` and `format` (a choice of `clicks` and
`time`); see the file.

## A bigger plugin: the network

The plugin `network` (`data/tiny-shell/plugins/network`) is the example of a
plugin that has more than one file, rows that do something and one part for each
system. Its files are loaded with `require`:

| File | What it is |
| ---- | ---------- |
| `plugin.lua` | The main file: chooses the backend, makes the widget, the timers and the actions of the rows. |
| `model.lua` | What does not depend on the system: the icons of the signal, the bands, the speed, which adapter is the main one. |
| `view.lua` | Makes the icon of the panel and the window from a list of adapters. It does not talk to the system, so a test looks at what it makes. |
| `nm.lua`, `sys.lua`, `bsd.lua` | The backends: Linux with `nmcli`, Linux with `/sys` and `ip`, the BSD systems with `ifconfig`. A backend gives `read(done)` and, when the system lets the user change things, `scan`, `toggle`, `connect` and `disconnect`. |
| `util.lua` | Small helpers. |

A backend reads the system and calls `done(adapters)`, a list of tables with the
state, the addresses and the speed of an adapter, what the user may do (`can_toggle`,
`can_connect`) and why not (`reason`); `model.lua` describes them. A new system is
a new backend that makes the same tables, and the window needs no change. The
rows that the user may not use are dimmed (`dim = true`), with the reason in a row
of their own.

Two things that the plugin does and other plugins may copy: it uses
`tiny.has_icon` to take the icon of a lock that a theme has and another one
when it has not, and it shows a late answer (the list of networks that was
searched for) only when `w:popup_open()` is true, with the `id` of every row
that can move, so the window keeps the row that is lit and the text typed.

The tests (`tests/plugin/test_network.cc`) copy the files into a plugin of
their own, replace `plugin.lua` by a script that looks at the model and the
parsers, and put scripts that print the files of `tests/plugin/network/` in
place of `nmcli`, `ip` and `iw`, so no network is touched and no card is needed.
The files with the output of `ifconfig` of FreeBSD, OpenBSD and NetBSD are the
output of real machines; the ones with a Wi-Fi are written by hand after the
documented output.

## A small plugin that changes the shell: the theme

The plugin `theme` (`data/tiny-shell/plugins/theme`) is the smallest plugin that
does something: a button with an icon that shows `tiny.theme_mode()` (the moon
for `"dark"`, the sun for `"light"`, a half circle for `"auto"`) and a click
that calls `tiny.set_theme` with the next mode. It reads the mode after the
call instead of keeping its own
copy, so the icon is right when the shell did not change (a build without the
service) and `tiny.on_config` keeps it right when the style is changed in
`tiny-settings`. `model.lua` holds the two small decisions (the icon of a mode,
the mode that a click changes to), so a test looks at them without a panel.

## A plugin that changes things: the volume

The plugin `volume` (`data/tiny-shell/plugins/volume`) has the same parts and
shows what a plugin does when the user can change things quickly:

- A slider that is dragged calls its function many times, so only one program
  for a control runs at a time and of the changes that wait only the newest is
  kept (`send` in `plugin.lua`).
- The plugin shows what the user set at once, and an answer of the system that
  is older than the last change is thrown away.
- A change made elsewhere is told by a monitor (`tiny.watch`) where the system
  has one; the plugin still looks now and then.
- It tries the backends one after the other and keeps the first that answers;
  without any of them the icon stays, dimmed, and the window says why.
- Some programs end with the status 0 also when they failed (`mixer`,
  `mixerctl`), so the backend looks at what they wrote.

## A plugin of the keys: the brightness

The plugin `brightness` (`data/tiny-shell/plugins/brightness`) is the example
of `tiny.on_key` and of a widget that is optional:

- It takes `XF86MonBrightnessUp` and `XF86MonBrightnessDown` by a setting that
  can also make the keys only show what the system did (`tiny.after` and a
  look), as it does by default where the kernel changes it (`tiny.platform`),
  or leave them to other programs; a key that it does not get is logged.
- The icon is made when the first look finds a backlight, and not at all when
  the setting says no; the keys work without it, and the checks of the timer
  run only while there is an icon.
- A step is snapped to the levels of the backlight (`unit` in `model.lua`): a
  backlight with seven levels moves by a level, not by 5 % that would round to
  the same one.
- The backend of Linux (`sysfs.lua`) reads `/sys/class/backlight`, so the
  checks do not start a program and a backlight that nothing can change still
  has the icon; a test points it to a directory of its own (`sysfs.SYS`). A
  change tries `busctl`, `dbus-send` (both ask logind) and `brightnessctl` in
  this order, and the one that worked is tried first the next time.
- A change of a key or of the wheel that fails shows its reason in the pill.

The tests (`tests/plugin/test_brightness.cc`) run every backend on Linux: the
plugin sets `tiny.platform` before it chooses the backends, and scripts print
the files of `tests/plugin/brightness/` in place of the programs. The PATH of
these tests has only the scripts, so a test never changes the real backlight. The outputs of
`wsconsctl` and of `sysctl hw.acpi` are written by hand after the documented
format.

## A plugin for each system: the system monitor

The plugin `system-monitor` (`data/tiny-shell/plugins/system-monitor`) reads
numbers that every system keeps somewhere else, and shows five small buttons
(the processor, the memory, the swap, the download and the upload). It is the
example of a plugin that is made of a model, a reader for each kind of system
and a part that shows:

| File | What it is |
| ---- | ---------- |
| `plugin.lua` | Chooses the reader, makes the buttons that the settings and the system want, remembers the last sample and puts the numbers on the buttons and in the window. |
| `model.lua` | Makes numbers of the text that the systems print: the parsers, the load of the processor from two samples, the speed from two counters, the text of a percentage and of a speed. It does not talk to the system. |
| `linux.lua` | Reads `/proc` and `/sys` at once; a network adapter counts when it is a card (`/sys/class/net/<name>/device`). |
| `bsd.lua` | One `sh -c` script of `sysctl`, `top`, `vmstat`, `swapctl`, `swapinfo` and `netstat` for FreeBSD, OpenBSD and NetBSD; a part that fails is only missing in the sample. |

Things that other plugins may copy: a sample is read by one function that calls
`done(sample)`, and a part that the system does not tell (a computer without
swap) is `nil`, which only means no button for it; the speed is the difference
of two samples, so the first sample shows `--`; and the buttons are made again
only when the set of them changes (a setting, or a swap that appeared), so the
others do not move on every change.

The tests (`tests/plugin/test_system_monitor.cc`) run the model and the readers
on the files of `tests/plugin/system-monitor/`, which are the output of real
Linux, FreeBSD, OpenBSD and NetBSD machines, and put scripts that print them in
place of `sysctl`, `top`, `vmstat`, `swapctl`, `swapinfo` and `netstat`, so any system
runs the tests of every system.

## Trying a plugin

```sh
mkdir -p ~/.local/share/tiny-shell/plugins
cp -r examples/plugins/hello-panel ~/.local/share/tiny-shell/plugins/
```

then open `tiny-settings`, choose Plugins, switch the plugin on, open its settings
(Right), change a value and save. The result shows at once. To see the messages of
`tiny.log` and the errors, start the shell from a terminal (`tools/run-xephyr.sh`
does it in a nested server) and look at its standard error. A plugin that
changed on disk is read again after `tiny-shell --reload` (a plugin that runs is
stopped and started when its set or its settings change; to load a changed
`plugin.lua`, switch the plugin off and on).

## Build and tests

The plugins are built when Lua 5.3 or newer is found by `pkg-config` (`lua5.4`,
`lua-5.4`, `lua54`, `lua5.3`...); `make LUA=no` leaves them out and `make LUA=yes`
insists on Lua. The code is in `lib/plugin/`: `plugin_info.*` (finding and reading
plugins, no Lua), `json.*`, `widgets.*`, `dbus_binding.*` (`tiny.dbus`, over `lib/dbus/`), `host.cc` (Lua) and `host_stub.cc` (the
build without Lua). The tests are in `tests/plugin/`; the host runs real Lua and
real programs against Xvfb. A new function of `tiny` needs a test there and an
entry on this page.
