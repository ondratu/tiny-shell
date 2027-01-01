==============
tiny-wallpaper
==============

---------------------------------------------
draw a picture as the wallpaper of the screen
---------------------------------------------

:Manual section: 1
:Manual group: tiny-shell manual

SYNOPSIS
========

**tiny-wallpaper** [**-m** *MODE*] [**-s** *STYLE*] [*FILE*]

DESCRIPTION
===========

**tiny-wallpaper** draws a PNG or JPEG *FILE* as the background of the root
window and publishes it in *_XROOTPMAP_ID*, so that transparent programs can
show it. The picture stays after the program ends.

Without a *FILE* and a *MODE* it uses the *[wallpaper]* section of
*tiny-shell.ini*; when the file is not there, the wallpaper of the style.

OPTIONS
=======

-m MODE, --mode MODE
    **fill** scales the picture to cover the screen, **center** draws it in the
    middle without scaling, **tile** repeats it. Without this option the
    *[wallpaper] mode* setting is used, else **fill**.

-s STYLE, --style STYLE
    The style whose wallpaper is the default, **dark** or **light**. Without
    it, the *[theme] style* setting is used.

-h, --help
    Print a short help and exit.

EXIT STATUS
===========

0 on success, 1 when the picture could not be drawn, 2 for a wrong argument.

FILES
=====

*~/.config/tiny-shell.ini*
    The *[wallpaper]* and *[theme]* settings, see
    https://ondratu.github.io/tiny-shell/configuration.html.

EXAMPLES
========

Show a photo in the middle of the screen::

    tiny-wallpaper -m center ~/Pictures/mountains.jpg

SEE ALSO
========

**tiny-shell**\ (1), **tiny-settings**\ (1)

The documentation: https://ondratu.github.io/tiny-shell/configuration.html

REPORTING BUGS
==============

https://github.com/ondratu/tiny-shell/issues

COPYRIGHT
=========

Copyright (c) Ondřej Tůma. BSD 2-Clause License.
