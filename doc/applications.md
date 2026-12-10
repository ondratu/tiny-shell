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

![tiny-settings, the section Keyboard](static/screenshots/settings-keyboard.png)

`tiny-settings` (**Settings** in the main menu) changes what most people want to
change without opening the [configuration file](configuration.md). The sections
are in a panel at the left and go from what you see to what the system does:
Appearance, Fonts, Panel & Dock, Displays, Keyboard, Power, Applications,
Session, Security and Plugins.

### Fields and buttons

There are three kinds of things in a section, and they look different:

| What it looks like | What it is | How to use it |
| ------------------ | ---------- | ------------- |
| A box with text | a text that you type | arrows, Home, End, Backspace and Delete move and erase; a click puts the cursor under the pointer; Ctrl+V, Shift+Insert and the middle button paste one line, Ctrl+C copies the whole field |
| A box between `‹` and `›` | one value of a few | the left and right arrows, Space and a click (left half back, right half on) go through the values; Backspace or Delete brings the default back |
| Plain text and a button | a summary of something that has a page of its own, like "3 on, 1 off" **Edit…** | press the button, or Return or Space when it has the focus |

Tab moves between the fields of a section, a click on a section or Ctrl+Page
Down and Ctrl+Page Up show another one. When the window is lower than the fields
(a small screen), they scroll with the wheel, a thin bar at the right edge shows
where you are, and Cancel and Save stay in place. A field with a wrong value
turns red and says what is wrong, and Save waits until it is right (and shows
the section of that field).

A page that a button opens has **Done** (or Return) to keep what you did there
and **Cancel** (or Escape) to take it back; the list of the fonts has
**Select** instead of Done, and the shortcuts, which you only look at, have
**Close**. Nothing is written before you press **Save** in the main form.

### The sections

#### Appearance

The style of the theme (Dark, Light or Automatic, which follows the time of day by the two
times that the light style begins and the dark one begins) and the style of the panel, of the dock
and of the launcher (Follow the theme, Light or Dark, so each can keep its look
in the other theme); the bar of the dock (full, half height with the icons
sticking out above it, or none); the wallpaper and how it covers the
screen; and the theme and the size of the mouse pointer.

The wallpaper is the path of a PNG or JPEG file, typed or pasted (there is no
file browser). A small picture above it shows that the path is right. Placement
is Fill, Center or Tile. Save draws a changed wallpaper at once; to remove one,
clear the row, and the plain color of the theme is back after the next login.

Pointer lists the cursor themes that are installed, the first choice is the one
of the system. It needs libXcursor in the shell, see
[the mouse pointer](configuration.md#the-mouse-pointer).

#### Fonts

The font (a family, or a list separated by commas like `DejaVu Sans,sans`), its
size and style, and how programs draw text.

The button **Choose…** next to the font (or Down in the field) shows the fonts
of the system: type to search, move with the arrows, Page Up and Page Down.
Under the list are the size, the style (the ones the family has) and a preview
of a sentence, so you see how it will look. Tab moves between the search, the
size and the style. **Select** (or Return) takes them into the form, Cancel (or
Escape) changes nothing.

Antialias, Hinting and Subpixel set how programs draw text. Default means that
nothing is set and the system (fontconfig) decides. They are the X resources
`Xft.antialias`, `Xft.hinting`, `Xft.hintstyle` and `Xft.rgba`; Save puts them
on the root window at once, so programs started later use them, and running
ones keep their look until they are restarted. GTK programs read their own
settings (XSETTINGS, GSettings).

#### Panel & Dock

The mode of the dock (Auto-hide, On, Off), the format of the clock,
**Applications**, Yes or No: the button with the
[menu of the applications](usage.md#the-menu-of-the-applications) next to the
main menu, and **Tray icons**, Yes or No: the icons of programs in the panel, see
[The system tray](configuration.md#the-system-tray). **Top left corner** is what
the pointer in the corner of the screen does: Nothing or Show desktop, see
[Show desktop](usage.md#show-desktop).

#### Displays

The scale of everything on the screen (100 %, 125 %, 150 %, 200 % or 250 %;
`[display] scale`, used after the next login), the primary and the secondary
monitor (the monitors that the system has, like
`1: DP-1 1920x1080`, or Auto) and where the secondary one is: Keep, Right, Left,
Above or Below the primary one. While the section is shown, each monitor shows
its number over all windows.

#### Keyboard

- **Layouts, Choose…**: all the layouts and variants of the system, like
  `Czech (QWERTY)`. Space or a click chooses one, and the letters that you
  type jump to the first name that begins with them. Up to four, numbered in
  the order of switching; the first is used at the start.
- **Switch**: the keys that switch the layout (Caps Lock, Win+Space,
  Ctrl+Shift, Alt+Shift and others, or None).
- **In panel**: show the layout in use next to the clock; with more layouts a
  click on it opens a menu.
- **Shortcuts, Show**: the keys of the shell, only to look at.

Without a chosen layout the keyboard stays as the system has it. See
[The keyboard](configuration.md#the-keyboard).

#### Power

**Display off** is the time without input after which the display is switched
off (Unchanged, Never, 5, 10, 15, 30 or 60 minutes) and **DPMS** says whether
the X server switches it off too, see
[the power saving of the display](configuration.md#the-power-saving-of-the-display).

**Commands, Edit…** opens the commands of Lock Screen, Restart, Shutdown,
Suspend and Hibernate of the main menu
([which one is used](configuration.md#restart-shutdown-and-sleep)). An empty
field is automatic and takes the key out of your file. Suspend item and
Hibernate item set to Hidden take the item off the menu, and typing a command
brings it back. A command from a global file (`/etc/xdg`) can't be removed from
your file, only replaced; such rows say that they come from the system file.

#### Applications

The terminal, and **App theme**: whether GTK and Qt programs are told the theme
and the font, see
[GTK and Qt applications](configuration.md#settings-for-gtk-and-qt-xsettings).

#### Session

**Autostart** (start the programs of `~/.config/autostart` and
`/etc/xdg/autostart`), **Programs, Edit…** (a switch for each of them, see
[Switching programs on and off](session.md#switching-programs-on-and-off)) and
**Confirm** (a dialog with a countdown before Logout, Restart and Shutdown, off
by default). See [The session](session.md).

#### Security

**Lock after** is the time from the moment the display is switched off to the
lock of the screen (Never, Immediately, 1, 2, 5, 10 or 30 minutes). **Sleep
lock** locks the screen also before a sleep that the main menu did not start,
such as a closed lid (it needs logind). **Lock style** is the look of the lock
screen.

#### Plugins

![tiny-settings, the section Plugins](static/screenshots/settings-plugins.png)

The section is the list of the installed plugins itself: a switch for each,
where it comes from and, for a plugin that has settings, the button
**Settings…**. See [Switching plugins on and off](plugins.md#switching-plugins-on-and-off).
A shell built without Lua can't run plugins; the section then says "Not
supported" and **Manage…** opens the list, so you can still switch them off or
remove your own.

### Saving

**Save** (or Return) writes only what you changed to the configuration file of
your user, so the rest still comes from the global file, and closes the program.
The file is written anew, so **its comments are lost** (see
[Configuration](configuration.md#the-configuration-file)). Cancel or Escape
closes the program and writes nothing.

When a change takes effect:

| Change | When |
| ------ | ---- |
| Monitors, the wallpaper, the text rendering of programs started later | at once |
| Keyboard, plugins, mouse pointer, tray icons, top left corner, sleep lock, App theme, the commands of the main menu | at once: Save asks the shell to read its files |
| Everything else | after the next login, or after `tiny-shell --reload` (the scale and the font of the shell itself need a restart of the shell) |

A few keys are only in the configuration file: how the lock checks the password
(`[lock] auth`, `pam_service`, `checker`, `pwcheck`), where a wrong value can
keep you from unlocking the screen, and the favorites of the dock, which you
change in [the dock](usage.md#the-dock-and-the-favorite-applications).

## Fonts

`build/tiny-fonts` (made by `make`) shows the font families of the system, the
list that `fc-list : family` prints, read from fontconfig. Every family is a
cell with "Aa" in the family (in the colors of the style) and its name under it. Type at the
top to search the families (Escape clears the search). Scroll with the wheel or
the keys, click a family (or press Return) to see its specimen: the small
letters, the capitals, the digits and the signs, then one sentence in 6, 9, 12,
15, 18, 24, 48 and 96 points (8 to 128 pixels at 96 dpi). The button Info (or I) at the top right shows
what is known about the family: the styles, the format, the languages, the files
of its faces and, from the font file itself, the full name, the version, the
designer, the license and the copyright. The header has the breadcrumbs "‹ Fonts
‹ Family": a click on Fonts goes to the list, a click on the family back to the
specimen. Escape and backspace go one step back, Ctrl+Q and Ctrl+W quit. The
window follows `[display] scale`, and the points of the specimen follow the DPI of
the display (`Xft.dpi`, which tiny-shell sets to 96 times the scale; 96 times
the scale when it is not set).
