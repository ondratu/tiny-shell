# The screen lock

How the lock is built and why. The use of it is described in
[Screen lock](../lock.md).

The password is the password of the system, so the lock has to ask the system.
Four programs do it, and each has only what it needs:

```
tiny-shell ──spawn──► tiny-lock ──pipe──► tiny-lock-auth ──stdin──► tiny-lock-pwcheck
 (a request only)     (the window,         (PAM, or a checker        (the only one with
                       the grabs, Entry)    that is configured)       privileges)
```

| Program | Source | Logic | Rights | Links |
| ------- | ------ | ----- | ------ | ----- |
| `tiny-shell` | `src/main.cc` | `lib/wm/lock_guard.*`, `lib/wm/sleep_request.*`, `lib/wm/logind.*`, the action `lock` in `lib/wm/manager.cc` | none | X, libdbus-1 (optional) |
| `tiny-lock` | `src/lock.cc` | `lib/app/lock_screen.*`, `lib/app/lock_session.*`, `lib/app/lock_arguments.*` | none | X, no libpam |
| `tiny-lock-auth` | `src/lock_auth.cc` | `lib/app/lock_auth.*`, `lib/app/lock_pam.*`, `lib/app/lock_protocol.*`, `lib/app/lock_check.*` | none | libpam (optional) |
| `tiny-lock-pwcheck` | `src/lock_pwcheck.cc` | `lib/app/pwcheck.*`, `lib/app/lock_check.*` | set-group-ID `shadow` or set-user-ID root | libcrypt |

1. **tiny-shell never sees a password.** It only asks for the lock (Super + L,
   the main menu, the action `lock`, or the idle time, see below) and watches it: `LockGuard` starts it again
   when it ends by a signal or with another status than 0 (unlocked) or 1 (it
   could not lock), up to five times in a row. `spawn.h` keeps the exit status of
   one watched child, because `reap_children()` collects all of them.
2. **tiny-lock** is a program of its own, so a crash or a restart of the shell
   does not unlock the screen: the window and the grabs belong to its connection
   to the X server. It does not link libpam, so a bug of a PAM module cannot reach
   the process that holds the grabs, and the process stays small. The window is
   an `override_redirect` window over the whole root window (every monitor); the
   keyboard is grabbed to the lock window (a key that has not come to the entry
   is given to it), so the typing can't reach another client, and the pointer is
   confined to the lock window with no cursor. The screen has three states
   (`LockScreen::State`): `Idle` (the time, the date and a hint), `Dialog` (the
   entry; **`tiny-lock-auth` is started only here and stopped when the dialog
   closes**, so biometrics run when somebody is there) and `Black` (no window
   mapped; woken by any input, which is not used for anything else). `Black`
   is the display that is off by software: `tiny-lock` asks for it whenever
   `[display] off_after` is set (DPMS can't be trusted, some drivers do
   nothing), and counts the time from the last input in any program
   (`LockOptions::from_last_input`, the counter of `IdleTime`), so a screen
   that comes after the time has passed is black at once. The shell does the
   same for an unlocked screen with `ScreenBlank` (`lib/wm/screen_blank.*`). `handle_input()` decides it for every key and
   pointer event. It rises when something covers it. A change of the monitors
   (RandR, `select_monitor_events()` as in the shell) makes `screen_changed()`
   fit the window and the dialog to the new screen. If a grab fails (another client
   holds one) it tries for two seconds and then exits with 1.
3. **tiny-lock-auth** runs one try and ends. It chooses the way (`resolve_backend`:
   PAM where it can work without the hash, then the checker, then
   `tiny-lock-pwcheck` if it has the bits) and asks through the protocol below.
4. **tiny-lock-pwcheck** is the only privileged code, kept to some hundreds of
   lines: the user is `getuid()` and never an argument, the password comes on the
   standard input, no environment is used, the only output is the exit status
   (0 right, 1 wrong, 2 can't be checked). It reads the hash, drops the rights
   for good (and verifies it), switches off core dumps, and wipes the password
   and the hash. A wrong password waits two seconds.

### The lock before the computer sleeps

The actions `suspend` and `hibernate` start the lock and wait until the screen
is locked before they ask logind or run their command (`SleepRequest`,
`lib/wm/sleep_request.*`, `Manager::check_sleep()`). Nothing is added to the
lock for it, so a locker of another project works too: the screen counts as
locked when a window that no window manager manages covers the whole screen and
another client holds the keyboard (`Manager::screen_locked()`). The shell tries
to grab the keyboard to find out and lets it go at once; `tiny-lock` tries for
two seconds, so it can't lose to that. A lock command that ends with 0 while
nothing covers the screen counts as a locker that goes on alone, but only in
the first 5 seconds and when the screen was not seen locked: later, or after
that, it is a lock that the user has unlocked. The screen has to stay locked
for 3 seconds before the command runs, longer than `tiny-lock` tries for the
keyboard, because it maps its window before it has the grab: the grab of
another program could pass for its own. For the same reason nothing is started
when the keyboard is held already. A lock that gave up (`LockGuard::failed()`),
that was unlocked again or that does not cover the screen in 15 seconds leaves
the computer awake.

A sleep that the shell did not start comes as `PrepareForSleep` of logind
(`lib/wm/logind.*`). The shell holds a delay lock of logind (`Inhibit` with
`delay`) all the time, starts the lock when the signal comes and gives the delay
lock back when the screen has been covered for half a second, when the lock
gave up, or after 4.5 seconds, below the 5 s that logind waits by default
(`SleepDelay`). A covered screen proves nothing when another program held the
keyboard before, so the whole time is given to the lock then. The delay lock is
taken again when the computer wakes up. The signal `Lock` of the session starts
the lock too; `Unlock` is ignored on purpose, a message on the bus must not open
the screen. The signals are believed only from the owner of the name of logind.
A request to lock that comes within 3 seconds after a lock that has ended is
not followed, so a `[commands] lock` that asks logind can't go round for ever.
Whether the lock has ended is looked at before every such decision
(`Manager::check_lock()`), not only by the watch every half second: the lid may
be closed right after the unlock.

### The lock after the display goes off

`[lock] delay` is the one part of the lock that lives in the shell: it counts
from the moment the display goes off, so the lock never comes before the
display (an open desktop behind a dark screen). `Manager::update_idle_lock()`
adds the delay to the time of the display (`[display] off_after`, or the
timeout that the X server has when that is not set, read by
`DisplayPower::timeout()`) and gives the sum to `IdleLock`
(`lib/wm/idle_lock.*`), which decides; `IdleTime` (`lib/wm/idle_time.*`) reads
the counter `IDLETIME` of the SYNC extension (libXext, already linked; the
extension MIT-SCREEN-SAVER would need another library for the same number) and
one timer wakes it. `IdleLock::check()` returns when to look next: the time
that is left to the limit, at least a second, so a computer that nobody uses is
woken once in the limit. A lock that runs (`LockGuard`) is not started again.
Without the counter the feature is off and one message says so. The shell
changes the time of the display and the lock together, because one depends on
the other (`set_display_off()` and `set_lock_delay()` both end in
`update_idle_lock()`).

`DisplayPower` (`lib/display_power.*`) is the small wrapper of DPMS. The shell
remembers what the server had before it set `off_after`, and puts it back when
the setting is taken out or `[display] dpms = no`.

`ScreenBlank` is an `override_redirect` black window over the whole screen with
no cursor. It takes no input and no grab: `Manager::check_screen_blank()` looks
at the idle time (an `IdleLock` with the limit `off_after`) and hides it when the
idle time falls under the limit, every 500 ms while it is shown and once in the
limit otherwise. While it is shown it is put on top again and fitted to the screen at every look,
except when `tiny-lock` runs: the window of the lock is above it, black after the
same time, and the cover goes away with the first input.

While an `IdleInhibitor` holds (a video, see `lib/wm/screen_saver_service.*`),
the manager calls `XResetScreenSaver` at the start, every 30 seconds and at the
end: it resets `IDLETIME` and the timers of the X server, so the black window,
DPMS and the idle lock need no second way to be held back, and other programs
that watch the idle time follow too. A screen that is locked, covered or
switched off by DPMS is not reset, which would wake it; its idle time goes on,
so a dark screen is locked at its time although a program holds.

## The protocol of tiny-lock and tiny-lock-auth

One line each way, text without a newline (`lib/app/lock_protocol.h`):

```
auth -> lock   PROMPT_HIDDEN Password:     ask, the answer is not shown
               PROMPT_VISIBLE Code:        ask, the answer is shown
               INFO text / ERROR text      tell
               RESULT OK | WRONG | FAILED text
lock -> auth   ANSWER text | CANCEL
```

There can be more questions in one try (a fingerprint, then a password; a code),
because PAM asks them. A result that is not understood is a failure: a damaged
line never unlocks. After `WRONG`, `tiny-lock` starts a new try at once (the check
has waited already); after `FAILED` or an end without a result it waits a second
so that it can't spin. A line longer than 4 kB ends the program.

## Rules

- **Fail closed.** With no way to check the password `tiny-lock` does not start
  (`tiny-lock --probe`), because a lock that can't be unlocked is worse than none.
- **No special bits from `make install`.** The mode is set by `make install-setuid`
  or by the packager.
- **The lock must survive its own crash:** see `LockGuard`. The gap is not closed
  completely (between the crash and the new start the screen is open).
- **Passwords in memory.** The entry overwrites the text (`Entry::clear()`, the
  destructor, `TextField::wipe()`); the buffers of the other programs do the same
  (`wipe()`). A password is never put in a command line, in the environment or in
  a log. The checkers are started with an empty environment.
- **Everything that can be tested without a display is in `lib/`** and has tests
  (`tests/app/test_lock_*.cc`, `test_pwcheck.cc`, `tests/wm/test_lock_guard.cc`).
  The tests use scripts as the programs that check, so the PAM and the rights are
  the only parts they can't run everywhere: the privileged path is tried by hand
  (see below).

## Checked by hand

Where the tests can't go (they run as an ordinary user), `tiny-lock-pwcheck` was
tried as a user with a known password and the group bit set: Debian stable and
Alpine (right, wrong and empty password, `--probe`, an argument, a locked
account, and without the bit). PAM through `tiny-lock-auth` was tried on Debian.
NetBSD 10 and FreeBSD 15: without the bit it says "can't check" (2); with the set-user-ID bit
(`make install-setuid`) a right password gives `RESULT OK`, a wrong one
`RESULT WRONG`, and the lock opens and closes (on FreeBSD with `PAM=no`). PAM
through `tiny-lock-auth` works there only for a process that may read
`master.passwd`: for an ordinary user it refuses the right password, which is why
`auto` leaves PAM out (shown on NetBSD; FreeBSD has the same `pam_unix` design).
Several monitors (Xinerama) were tried by hand, and a change of the screen size
while locked (Xephyr with RandR: the window grew with the screen).

## What is left

The plan is in `TODO-LOCK.md`: logind (`Lock`, `PrepareForSleep` with an
inhibitor, `SetLockedHint`), a command to switch the user, and the files of `/etc/pam.d` for
the distributions.
