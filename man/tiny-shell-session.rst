==================
tiny-shell-session
==================

--------------------------
start a tiny-shell session
--------------------------

:Manual section: 1
:Manual group: tiny-shell manual

SYNOPSIS
========

**tiny-shell-session** [*OPTION*]...

DESCRIPTION
===========

**tiny-shell-session** prepares a session and then runs **tiny-shell**\ (1).
A display manager starts it from *xsessions/tiny-shell.desktop*; with
**startx** or **xinit**, end *~/.xinitrc* with::

    exec tiny-shell-session

It sets **XDG_CURRENT_DESKTOP** and **XDG_SESSION_DESKTOP** when they are
empty, adds *~/.local/bin* to **PATH**, sets **XDG_DATA_DIRS** when it is
empty, and reads the environment file of the user. When there is no D-Bus
session bus and **dbus-run-session** is installed, the shell is started inside
a new bus.

The options are passed to **tiny-shell**.

FILES
=====

*~/.config/tiny-shell/environment*
    A shell script of the user that is read before the shell starts, for
    variables and commands of the graphical session.

SEE ALSO
========

**tiny-shell**\ (1)

The documentation: https://ondratu.github.io/tiny-shell/session.html

REPORTING BUGS
==============

https://github.com/ondratu/tiny-shell/issues

COPYRIGHT
=========

Copyright (c) Ondřej Tůma. BSD 2-Clause License.
