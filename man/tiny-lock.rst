=========
tiny-lock
=========

---------------
lock the screen
---------------

:Manual section: 1
:Manual group: tiny-shell manual

SYNOPSIS
========

**tiny-lock** [**--probe** | **--help**]

DESCRIPTION
===========

**tiny-lock** covers all the monitors, takes the keyboard and the pointer and
asks for the password of the user in the system. The password is checked by
**tiny-lock-auth**\ (1).

When the password cannot be checked, the screen is not locked: try
**tiny-lock --probe** after the installation.

It cannot stop a switch to a text console where the X server allows it.

OPTIONS
=======

--probe
    Only check that the password can be checked, and exit.

--help
    Print a short help and exit.

EXIT STATUS
===========

0
    The screen was unlocked, or **--probe** succeeded.

1
    The screen was not locked.

3
    An error after the screen was locked.

FILES
=====

*~/.config/tiny-shell.ini*
    The *[lock]* settings, see
    https://ondratu.github.io/tiny-shell/configuration.html.

SEE ALSO
========

**tiny-lock-auth**\ (1), **tiny-lock-pwcheck**\ (1), **tiny-shell**\ (1)

The documentation: https://ondratu.github.io/tiny-shell/lock.html

REPORTING BUGS
==============

https://github.com/ondratu/tiny-shell/issues

COPYRIGHT
=========

Copyright (c) Ondřej Tůma. BSD 2-Clause License.
