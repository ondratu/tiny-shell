# Using the shell

The panel, the dock, the launcher, the windows and the keys.

## The panel

The top panel has the logo (the [main menu](#the-main-menu)) and the
[Applications](#the-menu-of-the-applications) button at the left and the
[clock](configuration.md#the-clock) in the middle (a click on it opens a
dialog under the middle of the panel with the calendar and the
[notifications](#notifications-of-programs);
when there are any, their count is beside it). At the right, from the edge:

- the status icons of the plugins: battery, volume, network, bluetooth, brightness, theme;
- the [layout of the keyboard](configuration.md#the-keyboard) (a click opens a
  menu of the layouts);
- the other [plugins](plugins.md);
- the [system tray](configuration.md#the-system-tray) with the
  [status icons of applications](configuration.md#status-icons-of-applications).

A plugin that you switch on goes to the end of its part, farthest from the
edge; to move one, switch it off, save, and switch it on again. When the panel
is full, some plugins and then icons of programs are left out; the button `»`
lists them.

## Keyboard shortcuts

| Keys | What it does |
| ---- | ------------ |
| Super | the full screen launcher with search |
| Alt+F2 | the run dialog; Tab completes the name of a program |
| Alt+Tab, Alt+Shift+Tab | the window switcher |
| Alt+; | the window switcher for the windows of the current application |
| Alt+Space | the [window menu](#the-window-menu) of the active window |
| Alt+F4 | close the window |
| Super + T | open a terminal |
| Super + L | lock the screen, see [Screen lock](lock.md) |
| Super + D | [show the desktop](#show-desktop), again brings the windows back |
| F11 | fullscreen |
| Alt or Super + left button | move a window by any point of it |

`tiny-settings` shows the list too (Keyboard, Shortcuts). The shortcuts work in
every keyboard layout; Super + L, T and D need a Latin layout among the loaded
ones.

## The window switcher

Alt+Tab shows the running applications, the most recently used first, and
switches when Alt is released. Tab, Shift+Tab and the left and right arrows
move; the down arrow shows the windows of the application, the up arrow goes
back; Escape cancels.

## The launcher and the run dialog

Super opens the launcher, a full screen grid of the
[applications](configuration.md#where-the-launcher-looks-for-applications) with
a search by the name, the keywords and the program. The right button on an
application opens the same menu as in the dock, so you can add it to the
favorites without starting it. Alt+F2 opens the run dialog.

## The main menu

The logo at the left of the panel opens:

- **About Tiny Shell**: the version, the system and the license.
- **Settings**: [`tiny-settings`](applications.md#settings).
- **Applications** opens the launcher, **Terminal** the terminal of
  `[commands] terminal`.
- **Force Quit** starts `xkill`: click a window to end its program.
- **Suspend** and **Hibernate** lock the screen and put the computer to sleep,
  where the system allows it (see
  [Configuration](configuration.md#restart-shutdown-and-sleep)).
- **Restart** and **Shutdown**, **Lock Screen** ([Screen lock](lock.md)) and
  **Logout** (see [The session](session.md#ending-the-session)).

## The menu of the applications

The Applications button next to the logo opens the installed applications by
category, the favorites first. The pointer over a category shows its
applications, a click starts one; the arrows, Tab, Return and Escape work as
usual. `[panel] applications_menu = no` hides the button.

## The dock and the favorite applications

The dock has one icon for every application, the favorites first; a dot under
an icon stands for each of its windows.

- A click starts a favorite, or focuses the window of a running application;
  the next click goes to its next window. The middle button starts another
  instance of the application, the same as **New Window** in the menu.
- A click on the application that has the focus and one window hides the
  window (a click on it brings it back). `[dock] click_active = focus` keeps
  the window instead (Click on active in `tiny-settings`).
- While an application starts (from the dock, the launcher or the menus), one
  more dot under its icon changes its color until its window comes, at most
  10 seconds.
- Drag a favorite to move it; Escape cancels.
- The right button opens the menu: **New Window**, the actions of the
  application (such as "New Private Window"), **All Windows**, **Minimize
  Window** (**Minimize All Windows**), **Add to Favorites** or **Remove from
  Favorites**, and **Close Window**.

After the applications come the icons of [plugins](plugins.md), such as the
[disks](plugins.md#the-removable-media) that are plugged in.

`[dock] mode` says when the dock is shown: **autohide** (the default) hides it
when a window covers it and shows it, also over a full screen window, when the
pointer rests at the bottom edge of the screen, **on** always shows it, **off**
never. `[dock] bar` makes the bar
under the icons `full`, `half` high or `none`. Both are in `tiny-settings`.

## The window menu

The right button on the title bar or **Alt+Space** opens the menu of the window
(programs that draw their own title bar can open it too). It has only what the
window can do:

- **Maximize** or **Restore**, **Minimize**;
- **Move** and **Resize**: the window follows the pointer until you click,
  Escape puts it back;
- **Roll Up** or **Roll Down**: only the title bar stays (a double click on the
  title bar does the same);
- **Always on Top**;
- **Close**.

## Show desktop

**Super + D** minimizes all the windows, and pressing it again brings them
back; focusing any window brings them back too. A small message at the bottom
of the screen says what happened. The top left corner of the screen can do the
same: `[desktop] hot_corner = show-desktop` (Panel & Dock in `tiny-settings`).
`[dock] show_desktop = yes` puts an icon for it in the dock, for a screen
without a keyboard (Desktop icon in `tiny-settings`); a dot under it says that
the windows are hidden.

## Notifications of programs

The shell shows the notifications of programs (`notify-send`, mail, chat) as
cards under the panel: up to three, the newest on top. A click on a card brings
back the window of the program (and starts the program when it is not running),
the cross dismisses it, and a card may have buttons of its own. A card goes away
by itself, but the notification stays in the list, and the bell with the count
is in the panel beside the clock (`[panel] notifications` can show it always or
never).

A click on the bell or on the clock opens a dialog: the list of the
notifications at the left, the calendar at the right
([screenshot](screenshots.md#the-notifications)). The notifications of a
program are together under its name ("Mail (3)") with the button "Clear"; more
than three are folded to the newest, a click on the name opens them. "Dismiss
All" dismisses everything. The switch "Do Not Disturb" at the top stops the
cards, only the urgent ones still appear, and the bell in the panel is crossed
out; it stays on until you switch it off, also after a restart of the shell.

The text is plain, the markup is left out; a picture is shown when the program
sends its pixels or names an icon of the theme. Sounds are ignored. A running
`dunst` or `mako` keeps the name, and then the shell shows nothing.

## Startup notification

While an application that supports
[startup notification](https://specifications.freedesktop.org/startup-notification-spec/latest/)
starts, the pointer is busy, until its first window comes, the launch fails or
15 seconds pass.
