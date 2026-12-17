# Using the shell

The panel, the dock, the launcher, the windows and the keys.

## The panel

The top panel has the logo (the [main menu](#the-main-menu)) and the
[Applications](#the-menu-of-the-applications) button at the left and the
[clock](configuration.md#the-clock) in the middle (a click on it opens a
dialog under the middle of the panel with the calendar and the
[notifications](#notifications-of-programs);
when there are any, their count is beside it). At the right, from the edge:

- the status icons of the plugins: battery, volume, network, brightness, theme;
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
  the next click goes to its next window.
- Drag a favorite to move it; Escape cancels.
- The right button opens the menu: **New Window**, the actions of the
  application (such as "New Private Window"), **All Windows**, **Add to
  Favorites** or **Remove from Favorites**, and **Close Window**.

`[dock] mode` says when the dock is shown: **autohide** (the default) hides it
when a window covers it and shows it when the pointer rests at the bottom edge
of the screen, **on** always shows it, **off** never. `[dock] bar` makes the bar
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

## Notifications of programs

The shell shows the notifications of programs (`notify-send`, mail, chat,
downloads): up to three cards in the middle under the panel, the newest on top. A
card has the icon and the name of the program, a cross that dismisses the
notification, the summary in bold and the first line of
the text. A picture that the program sends, or its icon, is at the left. A
click on a card brings back the window of the program (also a minimized one),
tells the program (its default action, so a browser can choose the tab) and
closes the card; a card may have buttons of its own. The program is found by
the desktop file or the name it sends.

A card goes away by itself after a few seconds, but the notification stays in
the list, and the program is not told that it ended: the count `● 3` appears
in the panel beside the clock (`[panel] notifications` can show it always or
never). A click on it, or on the clock, opens a dialog
with the list of the cards as they were at the left, with how long ago each came
("Mail · 3 h ago"): up to 12 of the newest, as many as fit the screen, and the calendar
at the right. A click on a card does the same as a click on the
popup, even after hours, and starts the program when it is not
running; the cross dismisses it; "Dismiss all" dismisses everything. The
cards of a program that has more of them are together under a heading with the
name and the count ("Mail (3)"); its "Clear" dismisses just them. More than
three cards of a program are folded to the newest one; a click on the name
opens or folds the group. The
switch "Do not disturb" at the top of the list stops the popups: the
notifications wait in the list, only the urgent ones still appear. It is on
until you switch it off or the shell ends. A
program may keep a card on the screen until you close it (and does so for
urgent ones). Another notification daemon (`dunst`, `mako`) that runs already
keeps the name, and then the shell shows nothing and says so in its messages.

The text is shown as plain text: the markup of programs is left out. A picture
is shown when the program sends its pixels or names an icon of the icon theme.
Sounds are ignored.

## Startup notification

While an application that supports
[startup notification](https://specifications.freedesktop.org/startup-notification-spec/latest/)
starts, the pointer is busy, until its first window comes, the launch fails or
15 seconds pass.
