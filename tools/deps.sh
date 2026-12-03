#!/bin/sh
# The report of `make deps`: every library that the build needs or can use, its
# state and what a build would do with it. The Makefile passes what it found
# and the variables of the build in the environment.

row() {
    printf '%-11s %-18s %s\n' "$1" "$2" "$3"
}

# the version that pkg-config knows, MISSING, or BROKEN for a package that is
# there but cannot be used (one that it requires is missing)
version() {
    if pkg-config --exists "$1" 2>/dev/null; then
        pkg-config --modversion "$1"
    elif pkg-config --modversion "$1" >/dev/null 2>&1; then
        echo BROKEN
    else
        echo MISSING
    fi
}

# a state that the build cannot use
absent() {
    [ "$1" = MISSING ] || [ "$1" = BROKEN ]
}

# an optional library of the X server: name, make variable, its value (1 uses
# it), what a build without it lacks
x_library() {
    state=$(version "$1")
    if [ "$3" != 1 ]; then
        if absent "$state"; then
            row "$1" "$state" "not used: $4"
        else
            row "$1" "$state" "not used ($2=$3)"
        fi
    elif absent "$state"; then
        row "$1" "$state" "the build fails ($2=$3)"
    else
        row "$1" "$state" used
    fi
}

# an optional library with auto|yes|no: name, state, make variable, its value,
# what a build without it lacks
optional() {
    case $4:$2 in
    no:*) row "$1" "$2" "not used ($3=no)" ;;
    yes:MISSING | yes:BROKEN) row "$1" "$2" "the build fails ($3=yes)" ;;
    *:MISSING | *:BROKEN) row "$1" "$2" "not used: $5" ;;
    *:unknown) row "$1" "$2" "needs a compiler to tell" ;;
    *) row "$1" "$2" used ;;
    esac
}

if ! command -v pkg-config >/dev/null 2>&1; then
    echo "pkg-config is not installed: the libraries it knows show as MISSING"
fi
row library state "in this build"
# CXX may be a command with arguments (ccache g++)
# shellcheck disable=SC2086
if $CXX --version >/dev/null 2>&1; then
    compiler=1
    row compiler found "$CXX"
else
    compiler=
    row compiler MISSING "$CXX"
fi

for p in $REQUIRED_PKGS; do
    state=$(version "$p")
    if absent "$state"; then
        row "$p" "$state" "required, the build fails"
    else
        row "$p" "$state" required
    fi
done

# either of the two tells the monitors
without_randr="one monitor only"
without_xinerama="one monitor only"
[ "$XINERAMA" = 1 ] && without_randr="monitors are told by Xinerama only"
[ "$RANDR" = 1 ] && without_xinerama="monitors are told by RandR only"
x_library xrandr RANDR "$RANDR" "$without_randr"
x_library xinerama XINERAMA "$XINERAMA" "$without_xinerama"
x_library xcursor XCURSOR "$XCURSOR" "no cursor theme"

if [ -n "$LUA_PKG" ]; then
    lua=$(version "$LUA_PKG")
elif [ -n "$LUA_BASE" ]; then
    lua=found
elif [ -n "$compiler" ]; then
    lua=MISSING
else
    lua=unknown
fi
optional lua "$lua" LUA "$LUA" "no plugins (Lua 5.3 or newer)"

optional dbus-1 "$(version dbus-1)" DBUS "$DBUS" \
    "no logind, no status icons of applications"

if [ -n "$PAM_FOUND" ]; then
    pam=found
elif [ -n "$compiler" ]; then
    pam=MISSING
else
    pam=unknown
fi
optional pam "$pam" PAM "$PAM" "the screen lock asks a helper program"

if [ -z "$compiler" ]; then
    row crypt unknown "needs a compiler to tell"
elif [ -z "$CRYPT_FOUND" ]; then
    row crypt MISSING "required, the build fails (tiny-lock-pwcheck)"
elif [ -n "$CRYPT_LIBS" ]; then
    row crypt libcrypt required
else
    row crypt "in libc" required
fi

state=$(version gtest)
if absent "$state"; then
    row gtest "$state" "make check does not run"
else
    row gtest "$state" "used by make check"
fi
