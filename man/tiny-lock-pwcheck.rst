=================
tiny-lock-pwcheck
=================

-------------------------------------------
compare a password with the one of the user
-------------------------------------------

:Manual section: 1
:Manual group: tiny-shell manual

SYNOPSIS
========

**tiny-lock-pwcheck** [**--probe**]

DESCRIPTION
===========

**tiny-lock-pwcheck** is a helper of the screen lock on systems where PAM and
**unix_chkpwd** cannot be used. It is not meant to be run by hand. It reads one
line, the password, from its standard input and compares it with the hash of
the password of the user who runs it. It prints nothing; the answer is the exit
status. A wrong password is answered after two seconds.

To read the hash it needs to be set-group-ID **shadow** (Linux) or set-user-ID
**root** (BSD). **make install** does not set this, **make install-setuid**
does. The privileges are given up as soon as the hash is read.

OPTIONS
=======

--probe
    Tell whether the account has a password to unlock with.

Any other argument is refused.

EXIT STATUS
===========

0
    The password is right, or **--probe** succeeded.

1
    The password is wrong.

2
    It cannot be checked.

SEE ALSO
========

**tiny-lock**\ (1), **tiny-lock-auth**\ (1)

The documentation: https://ondratu.github.io/tiny-shell/lock.html

REPORTING BUGS
==============

https://github.com/ondratu/tiny-shell/issues

COPYRIGHT
=========

Copyright (c) Ondřej Tůma. BSD 2-Clause License.
