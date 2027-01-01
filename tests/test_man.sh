#!/bin/sh
# Test of the manual pages in the Makefile (man-check, install-man,
# uninstall), run by `make check` from the root of the repository. MAKE is the
# one of that run.
set -u
MAKE=${MAKE:-make}
unset MAKEFLAGS MFLAGS
# the places of an installation are the ones of the test, whatever the run says
unset PREFIX DESTDIR BINDIR DATADIR MANDIR

stage=$(mktemp -d) || exit 1
trap 'rm -rf "$stage"' EXIT
rc=0

fail() {
    echo "test_man: $1" >&2
    rc=1
}

run() {
    "$MAKE" -s --no-print-directory "$@" 2>&1
}

run man-check >/dev/null || fail "man-check fails on the sources"

# a program without a page, and a page without a program
if out=$(run man-check INSTALLED_PROGS=tiny-new); then
    fail "man-check accepts a program without a page"
fi
case $out in
    *"man/tiny-new.1 is missing"*) ;;
    *) fail "the missing page is not named: $out" ;;
esac
case $out in
    *"man/tiny-shell.1 has no program"*) ;;
    *) fail "the page without a program is not named: $out" ;;
esac

run install-man DESTDIR="$stage" PREFIX=/usr >/dev/null ||
    fail "install-man fails"
for source in man/*.rst; do
    name=${source##*/}
    [ -f "$stage/usr/share/man/man1/${name%.rst}.1" ] ||
        fail "${name%.rst}.1 is not installed"
done

run install-man DESTDIR="$stage" MANDIR=/opt/man >/dev/null
[ -f "$stage/opt/man/man1/tiny-shell.1" ] || fail "MANDIR is not used"

run uninstall DESTDIR="$stage" PREFIX=/usr >/dev/null || fail "uninstall fails"
left=$(find "$stage/usr" -name '*.1')
[ -z "$left" ] || fail "uninstall leaves $left"

exit $rc
