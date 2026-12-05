# tiny-demo, the test application

`tiny-demo` exercises what a window manager and a desktop shell offer to
applications, and says what it observed. It is meant to be proven right in
another environment first (GNOME Shell, and an EWMH manager in a native X
session for what GNOME lacks) and only then used to test tiny-shell. So it is
built on the [widgets](code-layout.md) only, shares no code with the shell, and
follows the specifications, not what the shell does. The plan is in
[TODO-DEMO.md](https://github.com/ondratu/tiny-shell/blob/master/TODO-DEMO.md).

It is not a part of the shell: `make` does not build it and `make install` does
not install it.

```sh
make demo                       # build/tiny-demo
build/tiny-demo                 # the window
build/tiny-demo list            # the commands and their arguments
build/tiny-demo --run 'wm info; sleep 1'
```

Ctrl+Q or Ctrl+W close the window.

## Scripts

A script has one command a line, or separated by `;`. A command is its name,
then `key=value` arguments; some arguments may also be given as plain words
(`sleep 2`). A text with spaces is quoted: `"..."` (with `\"`, `\\` and `\n`)
or `'...'`. `#` at the start of a word begins a comment.

A `\` at the end of a line makes a command go on in the next one.

The whole script is read before the first command runs: a wrong command or a
wrong value of an argument stops it before anything happens. Every command that
runs gives one line of JSON, also the one that waits when the window is closed
(`fail`):

```json
{"command":"wm info","status":"ok","data":{"name":"GNOME Shell"}}
```

| Status | Meaning |
| ------ | ------- |
| `ok` | what the program can observe is as it should be |
| `fail` | what was observed is wrong |
| `unsupported` | the environment does not offer what the command needs |
| `manual` | only a person can see whether it is right |
| `error` | the command itself is wrong |

`reason` says why for all but `ok`. The exit status is 0 when all passed, 1
when a check failed (with `--strict` also when something is not supported), 2
for a wrong command line, command or argument, 3 when there is no display.

## Commands

| Command | What it does |
| ------- | ------------ |
| `wm info` | the name of the window manager, `_NET_SUPPORTED`, the desktops, the work area, the screen, the monitors and the session; `unsupported` without a manager that follows [EWMH](https://specifications.freedesktop.org/wm-spec/latest/) |
| `sleep SECONDS` | waits, the events go on meanwhile |

`tiny-demo` is an X11 program. In a Wayland session it runs through Xwayland,
and `wm info` says what the session tells about itself.
