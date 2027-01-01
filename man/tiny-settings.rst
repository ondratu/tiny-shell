=============
tiny-settings
=============

---------------------------------
change the settings of tiny-shell
---------------------------------

:Manual section: 1
:Manual group: tiny-shell manual

SYNOPSIS
========

**tiny-settings** [**--help**]

DESCRIPTION
===========

**tiny-settings** is a window that changes most of the configuration of
**tiny-shell**\ (1): the appearance, the fonts, the panel and the dock, the
displays, the keyboard, the power saving, the default applications, the
session, the screen lock and the plugins.

**Save** writes the configuration file of the user, tells the running shell to
read it and closes the window. Most changes take effect at once; the scale and
the font of the shell need a new login. Comments in the file are lost.
**Cancel** writes nothing.

The default programs for folders, web pages and pictures are saved with
**xdg-mime** instead.

OPTIONS
=======

--help
    Print a short help and exit.

KEYS
====

**Return**
    Open the list or the page of a field that has one, else save. On such a
    page, keep the choice and close it.

**Escape**
    Close a page without its changes; elsewhere quit without saving.

**Ctrl+Q**, **Ctrl+W**
    Quit without saving.

**Ctrl+Page Up**, **Ctrl+Page Down**
    Move to the previous or the next section.

EXIT STATUS
===========

0 on success, 1 when the window could not be opened, 2 for a wrong argument.

FILES
=====

*~/.config/tiny-shell.ini*
    The file that is written, see
    https://ondratu.github.io/tiny-shell/configuration.html.

*~/.config/mimeapps.list*
    The default applications.

*~/.config/autostart/*
    Written when programs of the autostart are switched on or off.

*~/.local/share/tiny-shell/plugins/*
    The plugins of the user; **Save** deletes the ones that were removed in the
    list.

SEE ALSO
========

**tiny-shell**\ (1), **tiny-fonts**\ (1), **tiny-wallpaper**\ (1)

The documentation: https://ondratu.github.io/tiny-shell/applications.html

REPORTING BUGS
==============

https://github.com/ondratu/tiny-shell/issues

COPYRIGHT
=========

Copyright (c) Ondřej Tůma. BSD 2-Clause License.
