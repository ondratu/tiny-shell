# tiny-demo, the test application

`tiny-demo` exercises what a window manager and a desktop shell offer to
applications, and says what it observed. It is meant to be proven right in
another environment first (GNOME Shell, and an EWMH manager in a native X
session for what GNOME lacks) and only then used to test tiny-shell. So it is
built on the [widgets](code-layout.md) only, shares no code with the shell, and
follows the specifications, not what the shell does. The plan is in
[TODO-DEMO.md](https://github.com/ondratu/tiny-shell/blob/master/TODO-DEMO.md).

It is not a part of the shell: `make` does not build it and `make install` does
not install it.

```sh
make demo                       # build/tiny-demo
build/tiny-demo                 # the window
build/tiny-demo list            # the commands and their arguments
build/tiny-demo --run 'wm info; sleep 1'
```

## The window

One row for every feature: buttons or a switch, and the last result or event of
the row; the latest one is shown below the rows in more lines. The controls run
the same commands as a script and print the same lines of JSON, where nothing
is cut. The switches follow what a script does. The window is shown also while
a script runs. Ctrl+Q or Ctrl+W close it.

## Scripts

A script has one command a line, or separated by `;`. A command is its name,
then `key=value` arguments; some arguments may also be given as plain words
(`sleep 2`). A text with spaces is quoted: `"..."` (with `\"`, `\\` and `\n`)
or `'...'`. `#` at the start of a word begins a comment.

A `\` at the end of a line makes a command go on in the next one.

The whole script is read before the first command runs: a wrong command or a
wrong value of an argument stops it before anything happens. Every command that
runs gives one line of JSON, also the one that waits when the window is closed
(`fail`):

```json
{"command":"wm info","status":"ok","data":{"name":"GNOME Shell"}}
```

| Status | Meaning |
| ------ | ------- |
| `ok` | what the program can observe is as it should be |
| `fail` | what was observed is wrong |
| `unsupported` | the environment does not offer what the command needs |
| `manual` | only a person can see whether it is right |
| `error` | the command itself is wrong |

`reason` says why for all but `ok`. The exit status is 0 when all passed, 1
when a check failed (with `--strict` also when something is not supported), 2
for a wrong command line, command or argument, 3 when there is no display or
the font of the theme can't be opened.

## Commands

| Command | What it does |
| ------- | ------------ |
| `wm info` | the name of the window manager, `_NET_SUPPORTED`, the desktops, the work area, the screen, the monitors and the session; `unsupported` without a manager that follows [EWMH](https://specifications.freedesktop.org/wm-spec/latest/) |
| `sleep SECONDS` | waits, the events go on meanwhile |
| `notify send SUMMARY` | sends a notification, `data.id` is its id. `body=`, `icon=`, `app=`, `urgency=low\|normal\|critical`, `category=`, `transient=1`, `timeout=` (milliseconds, `0` never, `-1` as the server likes), `actions=key:Label,key:Label`, `replace=ID\|last` |
| `notify close [ID]` | closes it (without an id the last one) and waits for `NotificationClosed` with the reason 3 |
| `notify caps` | the capabilities, the name and the versions of the server |
| `inhibit on` | asks that the session does not become idle (`reason=`); `data.cookie` |
| `inhibit off` | gives the inhibition back |
| `inhibit state` | whether this program inhibits now |
| `dialog open [NAME]` | opens a dialog of the main window, modal unless `modal=0`, and checks what the window manager does with it |
| `dialog close [NAME]` | closes it |
| `tray add [KIND]` | adds a status icon with a menu, of the kind `sni` (default) or `xembed` |
| `tray remove [KIND]` | removes the icon of the kind |
| `theme set light\|dark` | changes the variant of the theme of `tiny-demo`; the result is `manual`, a person looks at the windows |

`notify` follows the
[Desktop Notifications Specification](https://specifications.freedesktop.org/notification-spec/latest/),
`inhibit` the
[Idle Inhibition Service](https://specifications.freedesktop.org/idle-inhibit-spec/latest/)
(`org.freedesktop.ScreenSaver`). Both are `unsupported` without a session bus,
without the service, and in a build with `DBUS=no`; only `inhibit state`, which
asks nobody, is always `ok`.

Where the session manager of GNOME runs, `inhibit on` asks it whether the idle
time really is inhibited (`ok` or `fail`). Elsewhere the result is `manual`:
see whether the screen stays on. It is `manual` also when something else
inhibited the idle time before: the session manager does not tell whose an
inhibition is. The inhibition ends with the program, so a
script that is to be watched needs a `sleep` after it.

A notification is not closed when the program ends; the dialogs are.

A dialog has `WM_TRANSIENT_FOR`, the type `_NET_WM_WINDOW_TYPE_DIALOG` and,
when it is modal, `_NET_WM_STATE_MODAL`, all set before it is shown. Within two
seconds the window manager has to list it in `_NET_CLIENT_LIST_STACKING` above
the main window and keep the modal state; `data.focused` only tells whether it
is the active window. It is `unsupported` without a manager that follows EWMH or
supports the modal state, and `manual` when the stacking can't be read.
`tiny-demo` blocks no input of the main window itself, so a click there shows
what the window manager does.

`tray add sni` follows the
[StatusNotifierItem Specification](https://specifications.freedesktop.org/status-notifier-item-spec/latest/)
with a menu of `com.canonical.dbusmenu`. The hosts that exist use the names
`org.kde` and not the `org.freedesktop` of the text: the watcher of `org.kde` is
asked first. `ok` means that the watcher lists the item, whether the icon is
seen and its menu opens is for a person. It is `unsupported` without a watcher
or without a host. The menu has "Say hello", a separator, "Checked" and "Remove
icon"; `tray add` fails when the watcher goes or "Remove icon" is chosen while it
still waits. Every item has a D-Bus connection of its own, which `tray remove`
closes: the AppIndicator extension of GNOME keeps an item whose name alone was
released.

`tray add xembed` follows the
[System Tray Protocol](https://specifications.freedesktop.org/systemtray-spec/latest/)
and [XEMBED](https://specifications.freedesktop.org/xembed-spec/latest/):
the icon asks the owner of `_NET_SYSTEM_TRAY_S<screen>` to be docked, with the
visual of `_NET_SYSTEM_TRAY_VISUAL`. `ok` means that the tray took the window
and sent `XEMBED_EMBEDDED_NOTIFY` within three seconds, whether the icon is
seen is for a person. It is `unsupported` when there is no tray. The left and
the middle button are told as events, the right one opens the menu, the same
as that of `sni`, which `tiny-demo` draws itself.

`theme set` changes `tiny-demo` only: there is no standard way for an
application to change the theme of the desktop.

## Events

What happens by itself is printed as a line of its own, between the replies:

```json
{"event":"notification.action","data":{"id":12,"action":"open"}}
```

| Event | Data |
| ----- | ---- |
| `notification.closed` | `id`, `reason` (the number) and `why`: `expired`, `dismissed`, `closed`, `undefined` |
| `notification.action` | `id`, `action` (the key) |
| `notification.token` | `id`, `token` (the activation token) |
| `inhibit.lost` | `cookie`: the service that held the inhibition is gone |
| `dialog.closed` | `name`: a person or the window manager closed the dialog |
| `tray.activated` | `kind`, `how`: `activate`, `secondary`, `context` with `x` and `y`, or `scroll` with `delta` and `orientation`; `xembed` tells the first two only |
| `tray.menu` | `kind`, `item` (the label), `checked` for "Checked" |
| `tray.removed` | `kind`, `by`: the menu, the watcher that is gone or the connection of the item that is closed (`sni`), the tray (`xembed`) |

Only the signals of the notifications of this run are told. An event is seen
only while the program runs:

```sh
build/tiny-demo --run 'notify send Choose actions=yes:Yes,no:No; sleep 20'
```

`tiny-demo` is an X11 program. In a Wayland session it runs through Xwayland,
and `wm info` says what the session tells about itself.
