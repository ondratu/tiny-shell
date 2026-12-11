# Screen lock

`tiny-lock` covers all the monitors and asks for the password of your account
in the system.

## Locking the screen

- **Super + L** or **Lock Screen** in the [main menu](usage.md#the-main-menu),
  or `tiny-lock` from a terminal.
- After the display goes off, when `[lock] delay` is set (see
  [below](#when-the-screen-goes-off-and-is-locked)).
- Before the computer sleeps: by Suspend and Hibernate of the main menu, and
  with logind also by a closed lid (`[lock] before_sleep`).
- `loginctl lock-session`, with logind.

`[commands] lock` can name another locker (`slock`, `i3lock -n`).

The lock screen shows the time and the date. A click or a key opens the
password dialog; only then the system starts to check, so a fingerprint or a
face reader waits for you. Escape goes back to the time. When the display goes
off, the lock screen is black. If the lock crashes, the shell starts it again.

## When the screen goes off and is locked

| Setting | In `tiny-settings` | What it does |
| ------- | ------------------ | ------------ |
| `[display] off_after` | Power, Display off | switches the display off after this time without input |
| `[lock] delay` | Security, Lock after | locks the screen this long **after the display goes off**: `0` at once, 1 to 30 minutes, or `never` (the default) |

For example, `off_after = 5` and `delay = 5` switch the display off after 5
minutes and lock after 10. A video that plays keeps the screen on and unlocked.

## How the password is checked

`[lock] auth = auto` uses the first of these that works:

1. **PAM**: whatever the login of the system uses, a password, a fingerprint, a
   face or a token. Linux, in a build with PAM.
2. **`unix_chkpwd`** of Linux-PAM, in a build without PAM.
3. **`tiny-lock-pwcheck`**, which needs `sudo make install-setuid`: systems
   without PAM, FreeBSD and NetBSD.

When none works, `tiny-lock` refuses to lock and says why. Try it first:

```sh
tiny-lock --probe
```

| System | What to do |
| ------ | ---------- |
| Debian, Ubuntu, Fedora, Arch | build with PAM (`libpam0g-dev`, `pam-devel`, `pam`) |
| Alpine | `apk add linux-pam linux-pam-dev`, or `tiny-lock-pwcheck` |
| FreeBSD, NetBSD | `make PAM=no` and `sudo make install-setuid`; only the password works |
| OpenBSD | not supported yet |

PAM uses the service `tiny-lock`, which needs no file on Debian and Alpine.
Where it is refused, create `/etc/pam.d/tiny-lock` (`@include common-auth` on
Debian, `auth include system-auth` on Fedora and Arch) or set
`[lock] pam_service = login`. `[lock] checker` and `pwcheck` give the paths of
`unix_chkpwd` and `tiny-lock-pwcheck` when they are elsewhere.

`tiny-lock-pwcheck` is the only program of tiny-shell with special rights, and
it checks only the user who runs it. An account without a password is refused.

## What it does not do

- It can't stop a switch to a text console (Ctrl+Alt+F1) where the X server
  allows it; no X program can.
- Without logind (the BSD systems), closing the lid does not lock the screen.
- Another user can't log in from the lock screen.
