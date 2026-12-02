# Applications

The programs that come with tiny-shell.

tiny-shell comes with a few small programs of its own. They are built from the
same widget toolkit as the shell (see [For developers](developers/index.md)),
have a desktop file and an icon, so the launcher lists them and the dock shows
their icons.

| Program | What it is |
| ------- | ---------- |
| ![](static/icons/tiny-settings.svg) `tiny-settings` | the settings form, [below](#settings) |
| ![](static/icons/tiny-fonts.svg) `tiny-fonts` | the viewer of fonts, [below](#fonts) |
| ![](static/icons/tiny-shell.svg) `tiny-about` | a window with the version, the system and the license, started by the main menu |
| `tiny-wallpaper` | draws a picture as the background, see [Wallpaper](configuration.md#wallpaper) |
| `tiny-lock` | the screen lock, with `tiny-lock-auth` and `tiny-lock-pwcheck` that check the password, see [Screen lock](lock.md) |

## Settings

`build/tiny-settings` (made by `make`) has a panel at the left with the sections
and the fields of the chosen section. Every section has an icon before its name,
so it is easy to find. The sections go from what you see to what the system
does: Appearance, Fonts, Panel & Dock, Displays, Keyboard, Power, Applications,
Session, Security and Plugins. Ctrl+Page Down and Ctrl+Page Up go through them.
When the window is lower than the fields of a section (a small screen), the
fields scroll with the wheel, a thin bar at the right edge shows where you are,
and Tab brings the focused field into view; Cancel and Save stay in place.

- **Appearance:** the style of the theme (Dark or Light), the style of the panel,
  of the dock and of the launcher (Follow the theme, Light or Dark: each of them can keep its
  look in the other theme), the bar of the dock
  (full, half height with the icons sticking out above it, or none), the scale, the wallpaper and how it covers the
  screen (a small picture of the file above the path shows that the path is
  right), and the theme and the size of the mouse pointer (Pointer lists the
  cursor themes that are installed, the first one is the theme of the system;
  Save tells the shell, which changes the pointer at once. It needs libXcursor
  in the shell, see [the mouse pointer](configuration.md#the-mouse-pointer)).
- **Fonts:** the font (a family or a list of families separated by commas, like
  `DejaVu Sans,sans`), its size and style, and the rendering of text.
- **Panel & Dock:** the mode of the dock (Auto-hide, On, Off), the format of
  the clock and Tray icons, Yes or No (`[panel] system_tray`: the icons of
  programs in the panel, both kinds, see
  [The system tray](configuration.md#the-system-tray)). Save tells the shell,
  which adds or removes the icons at once.
- **Displays:** the primary and the secondary monitor (a choice of the monitors
  that the system has, like `1: DP-1 1920x1080`, or Auto), where the secondary
  one is (Keep, Right, Left, Above or Below the primary one). While this section
  is shown, the number of every monitor is on its screen, over all the windows,
  and Save applies the monitors at once.
- **Keyboard:** Layouts (a list of all the layouts and variants of the system,
  like `Czech (QWERTY)`: Space or a click chooses one, the letters that are typed
  find a name, up to four; they are numbered in the order of switching and the
  first one is used at the start), Switch (the keys that switch the layout: Caps
  Lock, Win+Space, Ctrl+Shift, Alt+Shift and others, or None), In panel (show
  the layout in use next to the clock; with more than one layout a click on it
  opens a menu to switch) and Shortcuts (a list of the keys of the shell, only
  to look at), see
  [The keyboard](configuration.md#the-keyboard). Save sets the keyboard at
  once; without a layout chosen the keyboard stays as the system has it.
- **Power:** Display off, the time without input after which the display is
  switched off: Unchanged (the X server keeps its setting), Never, 5, 10, 15, 30
  or 60 minutes (`[display] off_after`), and DPMS, Yes or No (`[display] dpms`,
  see [the power saving of the display](configuration.md#the-power-saving-of-the-display));
  both are read after `tiny-shell --reload`. A short note under each field
  says what it does. Commands opens a page with the commands of the main menu
  (`[commands] lock`, `reboot`, `poweroff`, `suspend` and `hibernate`, see
  [Restart, shutdown and sleep](configuration.md#restart-shutdown-and-sleep)):
  an empty one is automatic (logind or the command of the system, `tiny-lock`
  for the lock) and takes the key out of your file; Suspend item and Hibernate
  item set to Hidden take the item off the menu, and a command that you type
  brings it back. What a global file (`/etc/xdg`) has can't be taken away from
  yours: the empty rows and the items show it, marked as the system file, and
  you can only write another command over it. Done keeps the page, Cancel brings it back, and Save tells
  the shell, which uses the commands at once. Other things about power (what
  happens on a low charge) will come here.
- **Applications:** the terminal, and App theme, Yes or No (`[theme]
  xsettings`: GTK and Qt programs are told the theme and the font, see
  [GTK and Qt applications](configuration.md#settings-for-gtk-and-qt-xsettings)). Save
  tells the shell, which starts or stops telling them at once.
- **Session:** Autostart (start the programs of `~/.config/autostart` with the
  session), Programs (the list of those programs, marked as System or User, with
  a switch for each, see [Switching programs on and off](session.md#switching-programs-on-and-off))
  and Confirm (off by default: a dialog with a countdown before Logout,
  Restart and Shutdown; the programs are asked to close either way), see
  [The session](session.md).
- **Security:** Lock style (Follow the theme, Light or Dark, like the panel), Lock after, the time from the moment the display is switched off
  to the lock of the screen: Never, Immediately, 1, 2, 5, 10 or 30 minutes
  (`[lock] delay`; read after `tiny-shell --reload`), like Automatic Screen Lock
  of GNOME. Sleep lock, Yes or No (`[lock] before_sleep`): whether a sleep
  that the main menu did not start, such as a closed lid, locks the screen; it
  needs logind, see
  [Restart, shutdown and sleep](configuration.md#restart-shutdown-and-sleep).
  Save tells the shell, which follows it at once.
- **Plugins:** the list of the plugins (System, User or User replacing a system one), a switch for
  each, and the settings of a plugin when it has some; see [Plugins](plugins.md).

A few keys are only in the [configuration file](configuration.md): how the
lock checks the password (`[lock] auth`, `pam_service`, `checker`, `pwcheck`),
where a wrong value can keep you from unlocking the screen, and the favorites
of the dock, which you change in [the dock](usage.md#the-dock-and-the-favorite-applications).

A click on a section, or Ctrl+Page Down and Ctrl+Page Up, shows it. The form
shows the values in use now (the global file and the one of the user together).
A field has a cursor: the arrows, Home, End, Backspace and Delete work, and a
click puts the cursor where the pointer is. Ctrl+V, Shift+Insert and the middle
button paste the text of the clipboard or of the selection (one line of it),
Ctrl+C copies the text of the field. Tab moves between the fields of the
section. A field with a wrong value turns red and says what is wrong, and Save
waits until it is right (and shows the section where the wrong field is).

The button Choose... (or Down in the font field) shows a list of the fonts of
the system: type to search it, move with the arrows, Page Up and Page Down.
Under the list are the size and the style of the font, and a preview of a
sentence in the selected family, size and style, so you see how it will look
(the size follows `[theme] scale`, like in the shell). Tab moves between the
search, the size and the style; Up and Down change the size by a point in the
size field, and the arrows or a click change the style in the style field (it
offers the styles that the family has). Select (or Return) takes the three into
the form, Cancel (or Escape) goes back and changes nothing.

The rows Antialias, Hinting and Subpixel are choices, not text: the left and
right arrows, Space and a click go through the values, Backspace goes back to
Default. Default means that nothing is set and the programs keep what the system
(fontconfig) says. They set how the programs draw text, the way a GNOME settings
daemon does it for GTK, but through the X resources `Xft.antialias`,
`Xft.hinting`, `Xft.hintstyle` and `Xft.rgba`, which Xft (and so tiny-shell and
the programs that use Xft or read the resources, like Qt on X11) reads when a
program draws its first text. Save puts them into the `RESOURCE_MANAGER`
property of the root window at once (the other resources there stay), so the
programs that you start later use them; a program that runs keeps its look until
it is started again. tiny-shell also puts the values of the file there when it
starts, before it opens its first font. GTK programs read their own channels
(XSETTINGS, GSettings), which are not set by this.

The row Wallpaper is the path of a PNG or JPEG file, typed or pasted (there is
no file browser: it would be a program of its own, and Xlib has none). The row
Placement is a choice like the three above: Fill, Center or Tile. When one of
them changed, Save starts `tiny-wallpaper` at once, so you see the picture
without a new login. To remove a wallpaper, clear the row: the plain color of
the theme is back after the next login.

Save (or Return) writes the values you changed (`[theme] font`, `font_size`,
`font_style`, `[theme] scale`, `cursor_theme`, `cursor_size`, `style`, `[panel] style`, `[dock] style`, `bar`, `[launcher] style`, `[lock] style`,
`[commands] terminal`, `[xft] antialias`,
`hinting`, `rgba`, `[wallpaper] file`, `mode`, `[monitors]`, `[keyboard]` ...) to the file of
the user, so the others still come from the global file, in the way that is
described in [Configuration](configuration.md) (the comments of the file are lost), and closes the program.
Cancel or Escape closes it and writes nothing. tiny-shell reads the file only
when it starts, so a change of the rest is seen after you log out and in again
(or after `tiny-shell --reload`); only a change of the keyboard makes Save ask
the shell to read the file, so that the layouts are set at once.

## Fonts

`build/tiny-fonts` (made by `make`) shows the font families of the system, the
list that `fc-list : family` prints, read from fontconfig. Every family is a
cell with "Aa" in the family (in the colors of the style) and its name under it. Type at the
top to search the families (Escape clears the search). Scroll with the wheel or
the keys, click a family (or press Return) to see its specimen: the small
letters, the capitals, the digits and the signs, then one sentence in 8, 12, 16,
20, 24, 32, 64 and 128 pixels. The button Info (or I) at the top right shows
what is known about the family: the styles, the format, the languages, the files
of its faces and, from the font file itself, the full name, the version, the
designer, the license and the copyright. The header has the breadcrumbs "‹ Fonts
‹ Family": a click on Fonts goes to the list, a click on the family back to the
specimen. Escape and backspace go one step back, Ctrl+Q and Ctrl+W quit. The
sizes follow `[theme] scale`.
