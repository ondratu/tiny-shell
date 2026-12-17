# Won't do (for now)

What was judged and left out on purpose, with the reason and the condition
for coming back. Not to be mixed with todo.txt (the work) and backlog.md
(ideas that were not judged yet).

## `_NET_WM_BYPASS_COMPOSITOR` and `_NET_WM_OPAQUE_REGION`

- **Why not:** they are hints from a client to a compositor. tiny-shell is not
  one (see the README), and a compositor that runs next to it reads the
  properties from the client windows itself. There is nothing for the window
  manager to do, and listing them in `_NET_SUPPORTED` would promise
  something it does not do.
- **Back when:** tiny-shell gets a compositor of its own.

## Live thumbnails of windows

- **Why not:** a picture of a window (in Alt+Tab, in the dock or in an overview)
  needs the contents of windows that are covered or minimized. That is a
  compositor (offscreen pixmaps of every window, `XComposite`) or a copy of the
  windows by hand, and either costs memory and time on the old and small
  hardware that tiny-shell aims at. The switcher and the dock show the icon
  and the title.
- **Back when:** tiny-shell gets a compositor of its own, or an optional build
  feature that is off by default and costs nothing when it is off.

## The frame counter of `_NET_WM_SYNC_REQUEST` (the extended protocol)

- **Why not:** the second counter of `_NET_WM_SYNC_REQUEST_COUNTER` and the
  `_NET_WM_FRAME_DRAWN` / `_NET_WM_FRAME_TIMINGS` messages tell a compositor
  when a frame of the client was really drawn on the screen. tiny-shell is
  not a compositor (see the README); the basic counter is enough to resize at
  the speed of the client, and the code for the second one would never run.
- **Back when:** tiny-shell gets a compositor of its own.

## The signal `Unlock` of logind

- **Why not:** `loginctl unlock-session` asks the shell to open the screen
  without the password. The lock is there so that only the password opens it; a
  message on the bus, or a program that can send one, must not.
- **Back when:** somebody needs it (a remote unlock, a fingerprint reader that
  is handled by another program) and it can be switched on by a setting that is
  off by default.

## Fields of `tiny-settings` for how the lock checks the password

- **Why not:** `[lock] auth`, `pam_service`, `checker` and `pwcheck` are for a
  system where the automatic way does not work. A wrong value leaves a lock
  that takes no password, so they are set by somebody who reads the page about
  it, in the file. GNOME has no such settings in its Settings either.
- **Back when:** a common system needs one of them for an ordinary setup.

## Sounds of notifications

- **Why not:** the hints `sound-file`, `sound-name` and `suppress-sound` need
  a way to play a sound and a setting to turn it off, and the shell does not
  need sounds. The notification is shown without the sound.
- **Back when:** somebody needs it and it can be a plugin or a setting that is
  off by default.
