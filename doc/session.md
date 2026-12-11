# The session

How a session starts, which programs start with it, and how it ends.

## Starting

A display manager or `startx` runs `tiny-shell-session`, see
[Starting a session](install.md#starting-a-session).

### The environment file

Variables for everything you run (`EDITOR`, `PATH`) belong to `~/.profile`
(some display managers, such as LightDM, may not read it). What concerns only
the graphical session goes to `~/.config/tiny-shell/environment`, a shell
script that the session reads before the shell starts:

```sh
export GDK_SCALE=2
setxkbmap cz
xset r rate 250 40
```

## Autostart

The programs of `~/.config/autostart` and `/etc/xdg/autostart` start with the
session ([XDG Autostart](https://specifications.freedesktop.org/autostart-spec/latest/)),
after the panel and its tray. A file of yours wins over a system one with the
same name. For example `~/.config/autostart/clipboard.desktop`:

```ini
[Desktop Entry]
Type=Application
Name=Clipboard manager
Exec=clipit
```

A program meant for another desktop (`OnlyShowIn`, `NotShowIn`), switched off
(`Hidden=true`) or not installed (`TryExec`) does not start.
`[session] autostart = no` turns the autostart off.

### Switching programs on and off

In `tiny-settings`, Session, **Programs, Edit…** lists the programs; a click or
Space switches one. Switching off a system program creates a file with
`Hidden=true` in `~/.config/autostart`; the system file is not changed. A
program that can't start is dimmed with the reason.

## Ending the session

**Logout**, **Restart** and **Shutdown** ask every program to close, so it can
ask you to save your work. A dialog shows what is still open: **Cancel** stops
the logout, **Log Out Anyway** does not wait. `[session] confirm = yes` asks
before it starts, and goes on by itself after a minute.

Restart and Shutdown then use logind or the
[commands](configuration.md#restart-shutdown-and-sleep). **Suspend** and
**Hibernate** close nothing; they lock the screen first.

## Saving the session

The next login starts only the autostart programs: the shell does not remember
which programs ran and where. Restoring the session (XSMP) is
[not decided yet](roadmap.md#not-decided).
