# Backlog

Ideas that were not judged yet. Not to be mixed with todo.txt (the work) and
wont.md (what was judged and left out on purpose).

## Focus follows mouse

- **What:** an option that gives the keyboard focus to the window under the
  pointer, without a click (click to focus stays the default). GNOME has it as
  the hidden key `org.gnome.desktop.wm.preferences focus-mode`
  (`click`, `sloppy`, `mouse`).
- **Status:** not decided if it will be written at all. Lowest priority.
- **Notes:** `EnterNotify` on the frame calls a variant of
  `Manager::focus_window()` without the raise. Care is needed for modal
  dialogs, the dock and menus (no focus taken), and for `EnterNotify` that the
  user did not cause (a window that appears under a still pointer,
  `NotifyGrab`/`NotifyUngrab`). It needs a setting in the ini file and in
  `tiny-settings`.
- **Mentioned in:** `doc/comparison.md` (the symbol `?`).

## Background of the lock screen

- **What:** a picture (or a color) behind the time and the dialog of the lock
  screen, e.g. the wallpaper of the shell blurred or dimmed. Now the screen is
  black, which is also what the lock does after `[display] off_after`.
- **Status:** not decided. A setting `[lock] background` (a file, like
  `[wallpaper] file`, or `wallpaper` for the one of the shell) and a field in
  `tiny-settings`. `tiny-lock` has no image decoder: it would have to link the
  one of `lib/image/` (the size of the program, and the memory of a picture in a
  process that holds the keyboard), or the picture is drawn by `tiny-wallpaper`
  into a pixmap that the lock uses.

## Keys of brightness and volume

- **What:** the keys `XF86MonBrightness*` and `XF86Audio*` change the brightness
  and the volume. A key is only a request: the work is done by a command
  (`brightnessctl`, `wpctl`, `amixer`) that a setting names, as `[commands]
  lock` does, so the shell would not link anything new. The on-screen display
  of the plugins (`lib/wm/osd.*`) can show the new value; the volume plugin has
  the wheel over its icon but does not take the keys.
- **Status:** not decided. Today a program like `xbindkeys` can do it.

## Accessibility

- **What:** sticky and slow keys, high contrast, a larger cursor, a magnifier;
  the keyboard way to everything in the shell (see "Window menu" in `TODO`).
- **Status:** not decided. A screen reader (Orca, AT-SPI) works with any
  window manager that follows EWMH and does not need the shell, but tiny-shell
  does not publish accessibility on its own widgets.

## File manager

- **What:** a very small file manager of tiny-shell (browse, open with the
  associated application, copy, move, delete), as another small program like
  `tiny-fonts`. LXDE (PCManFM), Xfce (Thunar) and GNOME (Files) have one, the
  plain window managers do not.
- **Status:** not decided (`?` in `doc/comparison.md`). The README says it is
  not a desktop environment; if it comes, it stays tiny, with no desktop icons.

## Screenshot tool

- **What:** a small program (`tiny-screenshot`) that saves the screen, a
  window or an area to a PNG (`XGetImage`, a PNG encoder that the project
  already has or a small optional one), maybe with the Print key as an action.
  Xfce and GNOME have it, the plain window managers use `scrot` or `maim`.
- **Status:** not decided (`?` in `doc/comparison.md`). The scripts of the
  screenshots for the documentation could use it.

## Saving and restoring the session (XSMP)

- **What:** at the logout the programs that speak the X Session Management
  Protocol are asked to save their state, and the next login starts them again
  with it (`libSM`, `libICE`), like Openbox, Xfce and KDE do. The window manager
  also saves where its windows were.
- **Status:** not decided. It is not ruled out, because it may be useful to
  someone, but the programs that use it are few (a browser restores its own
  windows), and it needs two more libraries, so it would be an optional build
  feature that is off by default. The logout that lets the programs save their
  work does not need it (see `doc/session.md`).
- **Notes:** the shell would be the session manager and the window manager in
  one process, which means an ICE connection in the event loop and a list of the
  clients in `~/.local/state`. Programs that do not speak XSMP could be started
  again by their `WM_COMMAND` only, which restores little.
- **Mentioned in:** `doc/comparison.md` (the symbol `?`) and `doc/roadmap.md`.

## Show desktop button in the panel

- **What:** an optional icon in the panel (off by default) that runs the action
  `show-desktop`, like the button of Windows or the pager of other panels.
- **Status:** not decided, and doubtful. Super + D, the top left corner
  (`[desktop] hot_corner`) and the on-screen message already do the job, so the
  button would be a fourth way to one action, with a setting, a field in
  `tiny-settings`, tests and documentation to keep. It makes sense only if users
  without a keyboard shortcut (a touch screen) ask for it.
- **Notes:** the action and `_NET_SHOWING_DESKTOP` are there, so the work is a
  panel item and the setting (about an hour of code, more of tests and docs).
  Value for the user: the lowest possible (1).

## Scale as a setting of the display

- **What:** `[theme] scale` belongs to the display more than to the theme. The
  form of `tiny-settings` offers 100 %, 125 %, 150 %, 200 % and 250 % now and
  keeps the key in `[theme]`; a section `[display]` (next to `off_after`) could
  own it, with `[theme] scale` read as the old name.
- **Status:** not decided. X11 has one scale for the whole screen (a scale per
  monitor is not possible), so a central value is right; the question is only
  where the key lives and what to do with files that have the old one.
- **Notes:** GNOME offers the same steps (100 %, 125 %, 150 %, ...). The
  programs follow it through `Xft.dpi` and XSETTINGS (`Xft/DPI`,
  `Gdk/WindowScalingFactor`).
