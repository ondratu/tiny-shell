#!/bin/sh
# Test of `make deps` (the target and tools/deps.sh), run by `make check` from
# the root of the repository. MAKE and CXX are the ones of that run.
set -u
MAKE=${MAKE:-make}
CXX=${CXX:-c++}
unset MAKEFLAGS MFLAGS

empty=$(mktemp -d) || exit 1
trap 'rm -rf "$empty"' EXIT
rc=0

# run `make deps` with the variables of the arguments, into $out and $status
deps() {
    out=$("$MAKE" -s --no-print-directory deps CXX="$CXX" RANDR=1 XINERAMA=1 \
        XCURSOR=1 LUA=auto DBUS=auto PAM=auto "$@" 2>&1)
    status=$?
}

# the line of a library must match an extended regular expression
expect() {
    line=$(printf '%s\n' "$out" | grep "^$1 ")
    if ! printf '%s\n' "$line" | grep -Eq -- "$2"; then
        echo "test_deps: $1: expected '$2', got '$line'" >&2
        rc=1
    fi
}

succeeded() {
    if [ "$status" -ne 0 ]; then
        printf 'test_deps: make deps failed:\n%s\n' "$out" >&2
        rc=1
    fi
}

# the libraries of this build
deps
succeeded
for name in x11 xft xrender fontconfig xext freetype2; do
    expect "$name" '^[a-z0-9]+ +[0-9][^ ]* +required$'
done
for name in compiler xrandr xinerama xcursor lua dbus-1 pam crypt gtest; do
    expect "$name" '.'
done
expect gtest ' [0-9].*make check'
expect crypt '(in libc|libcrypt) +required'

# an empty variable of a library means auto, as no variable does
defines() {
    "$MAKE" -n --no-print-directory all CXX="$CXX" BUILD="$empty/build" "$@" \
        2>/dev/null | grep -Eo -- '-DTINY_HAVE_[A-Z]+' | sort -u
}
auto=$(defines LUA=auto DBUS=auto PAM=auto)
blank=$(defines LUA= DBUS= PAM=)
if [ "$auto" != "$blank" ]; then
    printf 'test_deps: LUA= DBUS= PAM= build with "%s", auto with "%s"\n' \
        "$blank" "$auto" >&2
    rc=1
fi

# a library that a variable leaves out is still looked for
deps RANDR=0 XCURSOR=0 LUA=no DBUS=no PAM=no
succeeded
# one that is not installed says what is lacking instead of the variable
expect xrandr 'not used( \(RANDR=0\)|: )'
expect xcursor 'not used'
expect lua 'not used \(LUA=no\)'
expect dbus-1 'not used \(DBUS=no\)'
expect pam 'not used \(PAM=no\)'

# the report is right with another goal next to it
deps help LUA=no PAM=no
succeeded
expect lua '^lua +([0-9][^ ]*|found|MISSING) +not used \(LUA=no\)'
expect pam '^pam +(found|MISSING) +not used \(PAM=no\)'
expect crypt '(in libc|libcrypt) +required'

# nothing that is missing stops the report, not even one that is insisted on
PKG_CONFIG_LIBDIR=$empty
PKG_CONFIG_PATH=
export PKG_CONFIG_LIBDIR PKG_CONFIG_PATH
deps LUA=yes DBUS=yes PAM=yes
succeeded
expect x11 'MISSING +required, the build fails'
expect xrandr 'MISSING +the build fails \(RANDR=1\)'
expect dbus-1 'MISSING +the build fails \(DBUS=yes\)'
expect gtest 'MISSING'
deps RANDR=0 DBUS=auto
succeeded
expect xrandr 'MISSING +not used'
expect dbus-1 'MISSING +not used'
if printf '%s\n' "$out" | grep -qi 'was not found'; then
    printf 'test_deps: notices of a build in the report:\n%s\n' "$out" >&2
    rc=1
fi

# a package whose requirements are missing cannot be used; an older pkg-config
# (1.8) has no version for it and it shows as missing
pc() {
    printf 'Name: %s\nDescription: test\nVersion: 9.9\n%s\n' "$1" "$2" \
        >"$empty/$1.pc"
}
pc dbus-1 'Requires: tiny-shell-nonexistent'
pc xrandr 'Requires: tiny-shell-nonexistent'
deps RANDR=0 XINERAMA=0
succeeded
expect dbus-1 '(BROKEN|MISSING) +not used'
expect xrandr '(BROKEN|MISSING) +not used: one monitor only'
expect xinerama 'MISSING +not used: one monitor only'
rm "$empty/dbus-1.pc" "$empty/xrandr.pc"

# either of RandR and Xinerama tells the monitors
pc xinerama ''
deps RANDR=0
succeeded
expect xrandr 'MISSING +not used: monitors are told by Xinerama only'
deps XINERAMA=0
succeeded
expect xinerama '9\.9 +not used \(XINERAMA=0\)'
rm "$empty/xinerama.pc"
deps XINERAMA=0
succeeded
expect xinerama 'MISSING +not used: monitors are told by RandR only'

# what pkg-config says on its own stays out of the report
printf '#!/bin/sh\necho tiny-shell-noise >&2\nexit 127\n' >"$empty/pkg-config"
chmod +x "$empty/pkg-config"
path=$PATH
PATH=$empty:$PATH
unset RANDR XINERAMA XCURSOR
out=$("$MAKE" -s --no-print-directory deps CXX="$CXX" 2>&1)
status=$?
PATH=$path
succeeded
if printf '%s\n' "$out" | grep -q tiny-shell-noise; then
    printf 'test_deps: output of pkg-config in the report:\n%s\n' "$out" >&2
    rc=1
fi

# without a compiler, what only a compiler can tell is not called missing
deps CXX=/nonexistent/c++
succeeded
expect compiler 'MISSING'
expect pam 'unknown'
expect crypt 'unknown'

exit $rc
