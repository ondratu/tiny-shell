# For developers

Thanks for your interest! These pages describe the core decisions of the
project. Everyone is expected to follow them; when a change needs to break
one, discuss it first and update the page together with the change. The short
version for GitHub is [CONTRIBUTING.md](https://github.com/ondratu/tiny-shell/blob/master/CONTRIBUTING.md).

| Page | What is in it |
| ---- | ------------- |
| [Technology and conventions](conventions.md) | C++17, make, the code style, geometry, strictness |
| [Layout of the sources](code-layout.md) | what is in `lib/`, `src/`, `data/`, `tests/` |
| [Architecture](architecture.md) | layers, the event loop, actions, themes, design principles |
| [Dependencies](dependencies.md) | what may be linked and how a new dependency gets in |
| [Writing plugins](plugins.md) | the Lua plugins of the panel: `plugin.ini`, the module `tiny`, two examples |
| [The screen lock](screen-lock.md) | the four programs of the lock, the rights of each, the protocol |
| [User interface guidelines](ui-guidelines.md) | how menus, buttons and the pointer behave |
| [Development setup and tests](testing.md) | building, the tests, coverage, CI |

The reference documentation of the widget toolkit will be added here later (see
the [roadmap](../roadmap.md)).

## Language

Everything in the repository is in English: source code, comments, commit
messages, issues and documentation.

## Goals that decide everything else

1. **Small.** Small source, small binary, small memory footprint. A feature
   that costs a lot of any of them needs a good reason.
2. **Few dependencies.** The shell runs with libX11, Xft, Xrender and Xext, and
   fontconfig and FreeType that Xft needs anyway (and the C and C++ standard
   libraries).
   See [Dependencies](dependencies.md).
3. **Standards first.** Use ICCCM, EWMH and freedesktop.org specifications as
   written. Applications and external tools must work without being told
   anything about tiny-shell. Do not invent private protocols when a
   standard one exists.
4. **Works on embedded systems with Xorg.** No D-Bus, systemd, GLib or GPU
   features are required. Everything extra is optional: a feature that needs a
   library is a make variable and can be built without it (`PAM`, `LUA`,
   `DBUS`); a library that most systems have may be used by default when it is
   found (`LUA=auto`, `DBUS=auto`), and the feature that needs it is compiled
   out when it is not. What uses D-Bus works without a bus at run time too.
5. **Correct before featureful.** A window manager that behaves properly with
   ordinary applications matters more than a new widget.

Out of scope (see [What it is not](../index.md#what-it-is-not)): a desktop environment, a compositor, Wayland.

## Documentation

The user documentation is short: it says what the user sees, what it does and
what can be set, so that the user finds the way in it. How it works inside
belongs to these developer pages or to the code, not to the user pages; the
defaults and the details of every option belong to the reference of the
configuration, not to the description of a feature. A change of behavior
changes the page that describes it.

## Commits

- Small, frequent commits are better than big, rare ones.
- The message is written in English, short, and says what is different from
  the user's point of view: what is new, fixed or changed in behavior. It does
  not describe implementation details.
- Do not mix a refactoring with a change of behavior in one commit.
