==============
tiny-lock-auth
==============

--------------------------------
check the password for tiny-lock
--------------------------------

:Manual section: 1
:Manual group: tiny-shell manual

SYNOPSIS
========

**tiny-lock-auth** [**--method** *METHOD*] [**--service** *NAME*]
[**--checker** *PATH*] [**--pwcheck** *PATH*] [**--probe**]

DESCRIPTION
===========

**tiny-lock-auth** is a helper of **tiny-lock**\ (1) and is not meant to be run
by hand, except with **--probe**. It runs one try of the password, talking to
the lock on its standard input and output, and ends. It has no privileges.

OPTIONS
=======

--method METHOD
    How to check: **auto** (the default) takes the first that works of PAM,
    **unix_chkpwd** and **tiny-lock-pwcheck**\ (1); **pam**, **checker**
    (**unix_chkpwd**) or **pwcheck** asks for one of them.

--service NAME
    The PAM service, **tiny-lock** by default.

--checker PATH
    Where **unix_chkpwd** is.

--pwcheck PATH
    Where **tiny-lock-pwcheck** is; by default next to this program.

--probe
    Check that the way can be used, print which it is and exit.

EXIT STATUS
===========

With **--probe**: 0 when the password can be checked, 1 when not (the reason is
on the standard error). For a try: 0 when a result was said, 2 for a wrong
option.

SEE ALSO
========

**tiny-lock**\ (1), **tiny-lock-pwcheck**\ (1)

The documentation: https://ondratu.github.io/tiny-shell/lock.html

REPORTING BUGS
==============

https://github.com/ondratu/tiny-shell/issues

COPYRIGHT
=========

Copyright (c) Ondřej Tůma. BSD 2-Clause License.
