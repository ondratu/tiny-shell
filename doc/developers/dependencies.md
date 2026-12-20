# Dependencies



- Allowed without discussion: libX11, Xft, Xrender, fontconfig and FreeType (Xft
  uses them; we use fontconfig for the list of fonts and FreeType to read the
  `name` table of a font file), libXext (the SYNC extension for resizing
  without tearing and for the idle time, DPMS for the power saving of the display, SHAPE
  for the half
  bar of the dock and the shape of the on-screen display, which also lets the
  pointer through) and, when needed for a feature, Xrandr or other extensions
  that are on every Xorg system.
- Everything else needs a discussion first and must be **optional at build
  time** (a make variable, with the feature compiled out when it is off).
- Optional at build time, now: **Lua** (5.3 or newer; the make variable
  `LUA=auto|yes|no`; `auto`, the default, uses it when `pkg-config` finds `lua5.4`,
  `lua-5.4`, `lua54`, `lua5.3`... and prints a notice when it does not). It runs the
  [plugins](plugins.md) of the panel and is linked by `tiny-shell`, and by the tools
  and the tests that link the shell library, as a shared library of the system
  (no Lua is vendored). Without it `lib/plugin/host_stub.cc` is built instead of
  `host.cc`, the plugins are listed in `tiny-settings` but nothing runs, and the
  program is smaller. Lua is on by default because the plugins are what gives the
  panel a battery, a network or a weather, and it costs no more than a shared library that
  nothing needs at run time when no plugin is switched on.
- Optional at build time, now: **libdbus-1**, the reference library of D-Bus
  (the make variable `DBUS=auto|yes|no`; `auto`, the default, uses it when
  `pkg-config` finds `dbus-1` and prints a notice when it does not). It is what
  logind, the status icons of applications, the `org.freedesktop.ScreenSaver`
  service and the portal settings (`color-scheme`) need; with them the shell is about
  150 kB of code bigger, and uses a few hundred kB of memory more while no icon
  is shown. Only `tiny-shell` (and the
  tests of the shell library) links it, and only `lib/dbus/libdbus.cc` includes
  its headers; without it `lib/dbus/no_dbus.cc` is built and there is no bus to
  connect to. sd-bus needs libsystemd, GDBus brings GLib: neither fits. At run
  time the shell does not need a bus, one that is missing or goes away is not
  an error.
- Optional at build time, now: **libpam** (the make variable `PAM=auto|yes|no`;
  `auto` uses it when `<security/pam_appl.h>` and `-lpam` are found, there is no
  `pkg-config` file on every system). Only `tiny-lock-auth` of the
  [screen lock](screen-lock.md) and the example `examples/password.cc` use it;
  the shell and `tiny-lock` do not link it. Without PAM the password goes to a
  program that checks it: `unix_chkpwd` of Linux-PAM (`make UNIX_CHKPWD=/path`
  sets where it is) or `tiny-lock-pwcheck`.
- **crypt()** (libcrypt: in the C library of musl and the BSD systems, a library
  of its own with glibc, which comes with its development files). Only
  `tiny-lock-pwcheck` links it, to compare a password with a hash.
- **Threads** (`-pthread`: the C library on current systems, the flag is for the
  older glibc). Used by `pthread_create` in the run dialog only (`std::async` and
  `std::future` cost 11 kB of the binary), see
  [the architecture](architecture.md).
- Programs of the system that are run, not linked: `xrandr` for the position of
  the secondary monitor and `setxkbmap` for the layouts of the keyboard (the
  compilation of a keymap is `xkbcomp`'s work and is not worth a library of
  ours). They are used only when the settings ask for it, and a message says
  when one is missing.
- Prefer a small vendored single-file library (public domain or permissive,
  e.g. `stb_image.h`) over a new shared library.
- Vendored libraries live in `lib/third_party/` unchanged, with their licence
  and the version in `lib/third_party/README.md`. They are compiled as system
  headers (`-isystem`), skipped by the formatter, the linter and the
  spell checker, and not counted in the coverage. Update them by copying the
  new files and the version, never by editing.
- Keep binary size and memory use in mind; do not add dependencies only for
  convenience.
