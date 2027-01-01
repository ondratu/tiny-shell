# Applications

The programs that come with tiny-shell. The launcher lists them and the dock
shows their icons. Every program has a manual page (`man tiny-shell`).

| Program | What it is |
| ------- | ---------- |
| ![](static/icons/tiny-settings.svg) `tiny-settings` | the settings, [below](#settings) |
| ![](static/icons/tiny-fonts.svg) `tiny-fonts` | the viewer of fonts, [below](#fonts) |
| ![](static/icons/tiny-shell.svg) `tiny-about` | the version, the system and the license (About in the main menu) |
| `tiny-wallpaper` | draws a picture as the background, see [Wallpaper](configuration.md#wallpaper) |
| `tiny-lock` | the screen lock, see [Screen lock](lock.md) |

## Settings

![tiny-settings, the section Keyboard](static/screenshots/settings-keyboard.png)

`tiny-settings` (**Settings** in the main menu) changes most of the
[configuration](configuration.md) without editing the file. Choose a section at
the left; a field with `‹ ›` goes through its values with the arrows or a
click, and **Edit…** opens a page of its own. **Save** (Return) writes your
changes and most of them take effect at once; **Cancel** (Escape) writes
nothing. From the keyboard, Shift+Tab at the first field (or Ctrl+Page Up and
Ctrl+Page Down anywhere) moves to the sections; Up and Down choose one, Tab or
Return goes back to the fields. The list of sections scrolls in a low window.

| Section | What it sets |
| ------- | ------------ |
| Appearance | the dark, light or automatic theme, the style of the panel, the dock and the launcher, the bar of the dock, the wallpaper, the mouse pointer |
| Fonts | the font of the shell (**Choose…** shows the fonts with a preview) and how programs draw text |
| Panel & Dock | when the dock is shown, the clock and the first day of the week in its calendar, when the count of notifications is in the panel, the Applications button, the tray icons, the top left corner |
| Displays | the scale (after the next login), the primary monitor and where the secondary one is; each monitor shows its number meanwhile |
| Keyboard | up to four layouts, the keys that switch them, the indicator in the panel, the list of the shortcuts |
| Power | when the display goes off, the commands of the main menu |
| Applications | the terminal, the programs that open folders, web pages and pictures, whether GTK and Qt programs follow the theme |
| Session | the [autostart programs](session.md#switching-programs-on-and-off), a confirmation before logout |
| Security | when the screen locks, the lock before sleep, the look of the lock screen |
| Plugins | the [plugins](plugins.md#switching-plugins-on-and-off) and their settings |

![tiny-settings, the section Plugins](static/screenshots/settings-plugins.png)

The favorites of the dock and how the lock checks the password are set only in
the file.

The programs for folders, web pages and pictures are not kept in the file of the
shell: **Save** runs `xdg-mime`, which writes `~/.config/mimeapps.list`, so every
program that follows the freedesktop.org specification (`xdg-open`, browsers,
file dialogs) uses the same choice. A field offers the installed programs that
can open that kind of files and starts with the one that `mimeapps.list` names.

## Fonts

`tiny-fonts` shows the fonts of the system. Type to search, click a font to see
a specimen in several sizes; **Info** (I) shows its styles, files, designer and
license. Escape goes back, Ctrl+Q quits.
