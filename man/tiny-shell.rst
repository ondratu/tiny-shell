==========
tiny-shell
==========

---------------------------------------------------
very small window manager and desktop shell for X11
---------------------------------------------------

:Manual section: 1
:Manual group: tiny-shell manual

SYNOPSIS
========

**tiny-shell** [**--replace**]

**tiny-shell** **--info** | **--reload** | **--version** | **--help**

DESCRIPTION
===========

**tiny-shell** is a reparenting window manager for X11 with a panel, a dock,
a menu of the applications, a full screen launcher, a run dialog and
notifications. It follows ICCCM, EWMH and the freedesktop.org specifications.

It is usually not started by hand: a display manager or **startx** runs
**tiny-shell-session**\ (1), which prepares the session and starts it.

Only one window manager can run on a display. Without **--replace**,
**tiny-shell** stops when another one runs.

OPTIONS
=======

--replace
    Take over from the window manager that is running now. It has to support
    the *WM_Sn* selection of ICCCM.

--info
    Print the version, the configuration files and the settings in use, and
    exit.

--reload
    Tell the **tiny-shell** that runs on the display to read the settings
    again, and exit.

-V, --version
    Print the version and exit.

-h, --help
    Print a short help and exit.

SIGNALS
=======

**SIGHUP**
    Read the settings again, as **--reload** does.

**SIGTERM**, **SIGINT**
    Stop.

EXIT STATUS
===========

0 on success, 1 when the window manager could not start or the request failed,
2 for a wrong option.

ENVIRONMENT
===========

**DISPLAY**
    The X display to manage.

**XDG_CONFIG_HOME**, **XDG_CONFIG_DIRS**
    Where the configuration is, by default *~/.config* and */etc/xdg*.

**XDG_DATA_HOME**, **XDG_DATA_DIRS**
    Where the applications, icons and plugins are.

**XDG_STATE_HOME**
    Where the shell keeps its state, by default *~/.local/state*.

**XDG_CURRENT_DESKTOP**
    Set to **tiny-shell** when it is empty; it decides which autostart
    programs and applications are for this desktop.

FILES
=====

*$XDG_CONFIG_DIRS/tiny-shell.ini*
    The configuration for all users.

*~/.config/tiny-shell.ini*
    The configuration of the user; its keys win. The keys are described at
    https://ondratu.github.io/tiny-shell/configuration.html.

*~/.local/share/tiny-shell/plugins/*
    The plugins of the user.

SEE ALSO
========

**tiny-shell-session**\ (1), **tiny-settings**\ (1), **tiny-lock**\ (1)

The documentation: https://ondratu.github.io/tiny-shell/usage.html

REPORTING BUGS
==============

https://github.com/ondratu/tiny-shell/issues

COPYRIGHT
=========

Copyright (c) Ondřej Tůma. BSD 2-Clause License.
