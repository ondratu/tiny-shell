# Requires GNU make (wildcard, shell, pattern rules).
#
# Override from the command line or environment as usual, e.g.:
#   make CXX=clang++ CXXFLAGS="-O2"   (or DEBUG=1 for a build to debug)
# Everything is built into $(BUILD) (build/ by default).

-include local/config.mk

ifdef DEBUG
BUILD ?= build-debug
else
BUILD ?= build
endif

# Clang is stricter, so it is the default compiler when it is installed (the
# newest versioned one if there is no plain clang++); g++ otherwise.
# Set CXX to choose another one.
ifeq ($(origin CXX),default)
CLANGXX := $(firstword $(shell command -v clang++ 2>/dev/null) \
    $(shell tools/newest.sh /usr/bin/clang++-[0-9]*))
ifneq (,$(CLANGXX))
CXX := $(CLANGXX)
endif
endif

# `make deps` reports what is installed: every library is looked for then, also
# one that the variables leave out (ASK_DEPS), and when it is the only goal,
# nothing that is missing may stop it (DEPS_ONLY)
ASK_DEPS := $(filter deps,$(MAKECMDGOALS))
DEPS_ONLY := $(if $(filter-out deps,$(or $(MAKECMDGOALS),all)),,1)

# Strict warnings. STRICT=1 turns them into errors (used by CI); it is not the
# default, so that a newer compiler does not break the build of a user.
WARNINGS = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
    -Wold-style-cast -Wnon-virtual-dtor -Woverloaded-virtual -Wcast-align \
    -Wnull-dereference -Wdouble-promotion -Wformat=2 -Wimplicit-fallthrough
CXX_VERSION := $(shell $(CXX) --version 2>/dev/null)
ifneq (,$(findstring clang,$(CXX_VERSION)))
WARNINGS += -Wextra-semi -Wunreachable-code
else
WARNINGS += -Wuseless-cast -Wduplicated-cond -Wlogical-op
endif
ifdef STRICT
WARNINGS += -Werror
endif

# HARDEN=1 adds the hardening flags for a release build (needs optimization,
# e.g. make HARDEN=1 CXXFLAGS="-O2"). Not the default: _FORTIFY_SOURCE needs
# glibc and _GLIBCXX_ASSERTIONS needs libstdc++.
ifdef HARDEN
HARDENING = -D_FORTIFY_SOURCE=3 -D_GLIBCXX_ASSERTIONS -fstack-protector-strong
endif

# fontconfig is a dependency of Xft; it is named because the list of fonts uses it.
# xext has the SYNC extension (resizing without tearing); freetype2 is used
# directly by the information about fonts (FreeBSD does not link it through Xft)
PKGS = x11 xft xrender fontconfig xext freetype2
REQUIRED_PKGS := $(PKGS)
# RandR (several monitors) is used when it is installed; RANDR=0 builds without
# it (the whole screen is one monitor then)
RANDR ?= $(shell pkg-config --exists xrandr 2>/dev/null && echo 1 || echo 0)
ifeq ($(RANDR),1)
PKGS += xrandr
endif
# Xinerama is the other way to tell the monitors (Xephyr +xinerama, old
# servers); used when it is installed, XINERAMA=0 builds without it
XINERAMA ?= $(shell pkg-config --exists xinerama 2>/dev/null && echo 1 || echo 0)
ifeq ($(XINERAMA),1)
PKGS += xinerama
endif
# Xcursor makes the cursors follow a theme ([theme] cursor_theme); used when it
# is installed, XCURSOR=0 builds without it (the cursors of the X server stay)
XCURSOR ?= $(shell pkg-config --exists xcursor 2>/dev/null && echo 1 || echo 0)
ifeq ($(XCURSOR),1)
PKGS += xcursor
endif
ifndef DEPS_ONLY
PKG_CFLAGS := $(shell pkg-config --cflags $(PKGS))
PKG_LIBS := $(shell pkg-config --libs $(PKGS))
endif

# PAM is optional and only tiny-lock-auth and the example examples/password.cc
# use it: PAM=auto (the default) uses libpam when it and its header are found,
# yes insists on it, no leaves it out. There is no pkg-config file on every system (NetBSD has
# libpam in the base system), so a small program is compiled and linked.
# UNIX_CHKPWD=/path is the helper of the password check without PAM.
PAM ?= auto
ifneq ($(ASK_DEPS)/$(PAM),/no)
PAM_FOUND := $(shell printf '\043include <security/pam_appl.h>\nint main() { return pam_start == 0; }\n' | \
    $(CXX) -x c++ - -lpam -o /dev/null 2>/dev/null && echo 1)
ifeq ($(PAM),no)
# only looked for, for `make deps`
else ifeq ($(PAM_FOUND),1)
PAM_CXXFLAGS = -DTINY_HAVE_PAM
PAM_LIBS = -lpam
else ifeq ($(PAM)$(DEPS_ONLY),yes)
$(error PAM=yes, but libpam and <security/pam_appl.h> were not found (libpam0g-dev, pam-devel, linux-pam-dev))
endif
endif
ifneq ($(UNIX_CHKPWD),)
CHKPWD_CXXFLAGS = -DTINY_UNIX_CHKPWD='"$(UNIX_CHKPWD)"'
endif

# Lua runs the plugins of the panel (lib/plugin/): LUA=auto (the default) uses
# Lua 5.3 or newer when it is found, yes insists on it, no builds a shell
# without plugins. pkg-config knows it under different names (lua5.4 Debian
# and OpenBSD, lua-5.4 FreeBSD, lua54 Alpine); NetBSD has Lua in the base
# system without a pkg-config file, so a small program is compiled and linked
# when pkg-config finds nothing.
LUA ?= auto
ifneq ($(ASK_DEPS)/$(LUA),/no)
LUA_PKG := $(firstword $(foreach p,lua5.4 lua-5.4 lua54 lua5.3 lua-5.3 lua53 lua, \
    $(shell pkg-config --atleast-version=5.3 $(p) 2>/dev/null && echo $(p))))
ifeq (,$(LUA_PKG))
LUA_BASE := $(shell printf 'extern "C" {\n\043include <lua.h>\n\043include <lauxlib.h>\n}\n\043if LUA_VERSION_NUM < 503\n\043error old\n\043endif\nint main() { return luaL_newstate() == 0; }\n' | \
    $(CXX) -x c++ - -llua -lm -o /dev/null 2>/dev/null && echo 1)
endif
ifeq ($(LUA),no)
# only looked for, for `make deps`
else ifneq (,$(LUA_PKG))
LUA_CFLAGS := $(subst -I,-isystem ,$(shell pkg-config --cflags $(LUA_PKG)))
LUA_LIBS := $(shell pkg-config --libs $(LUA_PKG))
LUA_DEFS := -DTINY_HAVE_LUA
else ifeq ($(LUA_BASE),1)
LUA_LIBS := -llua -lm
LUA_DEFS := -DTINY_HAVE_LUA
else ifeq ($(LUA)$(DEPS_ONLY),yes)
$(error LUA=yes, but Lua 5.3 or newer was not found (liblua5.4-dev, lua-devel, lua54))
else ifndef DEPS_ONLY
$(info Lua was not found: tiny-shell is built without plugins, LUA=no hides this notice)
endif
endif

# D-Bus (libdbus-1) is what logind, the status icons of modern applications and
# videos that keep the display on need (lib/dbus/): DBUS=auto (the default) uses
# it when pkg-config finds dbus-1, yes insists on it, no builds a shell without
# it.
DBUS ?= auto
ifneq ($(ASK_DEPS)/$(DBUS),/no)
DBUS_FOUND := $(shell pkg-config --exists dbus-1 2>/dev/null && echo 1)
ifeq ($(DBUS),no)
# only looked for, for `make deps`
else ifeq ($(DBUS_FOUND),1)
DBUS_CFLAGS := $(subst -I,-isystem ,$(shell pkg-config --cflags dbus-1))
DBUS_LIBS := $(shell pkg-config --libs dbus-1)
DBUS_DEFS := -DTINY_HAVE_DBUS
else ifeq ($(DBUS)$(DEPS_ONLY),yes)
$(error DBUS=yes, but libdbus-1 was not found (libdbus-1-dev, dbus-devel, dbus-dev, dbus))
else ifndef DEPS_ONLY
DBUS_NOTICE = D-Bus (dbus-1) was not found: tiny-shell is built without logind, \
    the status icons of modern applications and videos that keep the display on, \
    DBUS=no hides this notice
$(info $(DBUS_NOTICE))
endif
endif

# crypt() of tiny-lock-pwcheck is in libc (musl, BSD) or in libcrypt (glibc);
# CRYPT_LIBS is what the linker needs on this system
CRYPT_LIBS := $(shell printf '\043include <unistd.h>\n\043if __has_include(<crypt.h>)\n\043include <crypt.h>\n\043endif\nint main() { return crypt("a", "ab") == 0; }\n' | \
    $(CXX) -x c++ - -o /dev/null 2>/dev/null || echo -lcrypt)
# only `make deps` asks if there is a libcrypt to link at all
ifneq (,$(ASK_DEPS))
CRYPT_FOUND := $(shell printf '\043include <unistd.h>\n\043if __has_include(<crypt.h>)\n\043include <crypt.h>\n\043endif\nint main() { return crypt("a", "ab") == 0; }\n' | \
    $(CXX) -x c++ - $(CRYPT_LIBS) -o /dev/null 2>/dev/null && echo 1)
endif

# The version for --version: the tag, or the commit when there is no tag
TINY_VERSION ?= $(shell git describe --tags --always --dirty 2>/dev/null)

# X headers are system headers: their warnings are not ours to fix
SYS_CFLAGS := $(subst -I,-isystem ,$(PKG_CFLAGS))

# -Os: small is the first goal. -fno-rtti: nothing uses dynamic_cast or typeid
# (the typeinfo of the classes was 15 kB of the binary).
# -fno-asynchronous-unwind-tables: exceptions work, only a debugger or a signal
# handler can't unwind the stack without them (it was 9.5 kB of the binary).
# The debugging information (-g) is for development: make DEBUG=1 (it makes
# the libraries and the programs several times bigger).
ifdef DEBUG
CXXFLAGS ?= -Og -g
# TINY_LOG() prints only in this build
override CXXFLAGS += -DTINY_DEBUG
else
CXXFLAGS ?= -Os -fno-asynchronous-unwind-tables
endif
ifeq ($(RANDR),1)
override CXXFLAGS += -DTINY_RANDR
endif
ifeq ($(XINERAMA),1)
override CXXFLAGS += -DTINY_XINERAMA
endif
ifeq ($(XCURSOR),1)
override CXXFLAGS += -DTINY_XCURSOR
endif
override CXXFLAGS += -pthread -MMD -std=c++17 -fno-rtti -I./lib -isystem ./lib/third_party \
    $(SYS_CFLAGS) $(LUA_CFLAGS) $(LUA_DEFS) $(DBUS_CFLAGS) $(DBUS_DEFS) \
    $(WARNINGS) \
    $(HARDENING)
# -pthread: std::async (the run dialog reads PATH in a thread); old glibc needs it
LDLIBS = $(PKG_LIBS) $(LUA_LIBS) -pthread

# Two libraries. libtiny-widgets.a is the widget toolkit (lib/*.cc, the
# pictures in lib/image/ and the vendored libraries): it knows nothing about
# windows managers, and the shell, the settings and the font viewer all use it.
# libtiny-shell.a has the window manager and the shell (lib/wm/), the
# freedesktop.org files (lib/xdg/), the logic of the programs (lib/app/), the
# plugins (lib/plugin/) and D-Bus (lib/dbus/).
WIDGET_SRC = $(filter-out lib/third_party/%,$(wildcard lib/*.cc lib/image/*.cc))
SHELL_SRC = $(wildcard lib/wm/*.cc lib/xdg/*.cc lib/app/*.cc lib/plugin/*.cc \
    lib/dbus/*.cc)
# libtiny-demo.a is the logic of tiny-demo, the test application: it is built
# on the widgets and on the transport of D-Bus (lib/dbus/) and takes nothing
# else of the shell (`make layers`)
DEMO_SRC = $(wildcard lib/demo/*.cc)
LIB_SRC = $(WIDGET_SRC) $(SHELL_SRC) $(DEMO_SRC)
# the vendored libraries are built into the widgets, but not analyzed
VENDOR_SRC = $(wildcard lib/third_party/*.cc)
WIDGET_OBJ = $(WIDGET_SRC:%.cc=$(BUILD)/%.o) $(VENDOR_SRC:%.cc=$(BUILD)/%.o)
SHELL_OBJ = $(SHELL_SRC:%.cc=$(BUILD)/%.o)
DEMO_OBJ = $(DEMO_SRC:%.cc=$(BUILD)/%.o)
DBUS_OBJ = $(filter $(BUILD)/lib/dbus/%,$(SHELL_OBJ))
LIB_OBJ = $(SHELL_OBJ) $(WIDGET_OBJ)
WIDGET_LIB = $(BUILD)/lib/libtiny-widgets.a
SHELL_LIB = $(BUILD)/lib/libtiny-shell.a
DEMO_LIB = $(BUILD)/lib/libtiny-demo.a
# the order matters: the shell uses the widgets
LIB = $(SHELL_LIB) $(WIDGET_LIB)

EXAMPLES = $(patsubst examples/%.cc,$(BUILD)/examples/%,$(wildcard examples/*.cc))
TARGET = $(BUILD)/tiny-shell
FONTS = $(BUILD)/tiny-fonts
SETTINGS = $(BUILD)/tiny-settings
ABOUT = $(BUILD)/tiny-about
WALLPAPER = $(BUILD)/tiny-wallpaper
LOCK_PWCHECK = $(BUILD)/tiny-lock-pwcheck
LOCK_AUTH = $(BUILD)/tiny-lock-auth
LOCK = $(BUILD)/tiny-lock
# not installed and not a part of `all`, see `make demo`
DEMO = $(BUILD)/tiny-demo

PROGS = $(TARGET) $(FONTS) $(SETTINGS) $(ABOUT) $(WALLPAPER) $(LOCK_PWCHECK) \
    $(LOCK_AUTH) $(LOCK) $(DEMO) $(EXAMPLES)
OBJ = $(LIB_OBJ) $(DEMO_OBJ) $(BUILD)/src/demo.o $(BUILD)/src/main.o $(BUILD)/src/fonts.o $(BUILD)/src/settings.o \
    $(BUILD)/src/about.o $(BUILD)/src/wallpaper.o $(BUILD)/src/lock_pwcheck.o \
    $(BUILD)/src/lock_auth.o $(BUILD)/src/lock.o \
    $(addsuffix .o,$(EXAMPLES))
DEP = $(OBJ:.o=.d)

.PHONY: FORCE all release demo examples clean check coverage format lint lint-fast \
    lint-analyze asan cppcheck help deps layers install install-setuid uninstall
.DELETE_ON_ERROR:

all: $(TARGET) $(FONTS) $(SETTINGS) $(ABOUT) $(WALLPAPER) $(LOCK_PWCHECK) \
    $(LOCK_AUTH) $(LOCK)
	@# said again at the end: the first notice is far above by now
	$(if $(DBUS_NOTICE),@echo "$(DBUS_NOTICE)")

# A small binary without the debugging information, into build-release.
# CI measures the size with -flto on top of this (see ci.yml).
RELEASE_DIR = build-release
release:
	$(MAKE) BUILD=$(RELEASE_DIR) CXXFLAGS="-Os -fno-asynchronous-unwind-tables -DNDEBUG -ffunction-sections \
	    -fdata-sections" \
	    LDFLAGS="-s -Wl,--gc-sections" all

# make install [PREFIX=/usr] [DESTDIR=staging]: the programs, and what is in
# data/ (icons, desktop files, wallpapers) into share/. data/ has the layout
# of the share directory, so a copy is all that it takes.
PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
DATADIR ?= $(PREFIX)/share
INSTALLED_PROGS = $(TARGET) $(FONTS) $(SETTINGS) $(ABOUT) $(WALLPAPER) $(LOCK) \
    $(LOCK_AUTH) $(LOCK_PWCHECK)
# the script that starts a session (a display manager runs it, see
# data/xsessions/tiny-shell.desktop)
SESSION_SCRIPT = src/tiny-shell-session

install: all
	install -d $(DESTDIR)$(BINDIR) $(DESTDIR)$(DATADIR)
	for p in $(INSTALLED_PROGS); do \
	    install -m 755 $$p $(DESTDIR)$(BINDIR)/ || exit 1; done
	install -m 755 $(SESSION_SCRIPT) $(DESTDIR)$(BINDIR)/
	# the PNG wallpapers of the older versions are replaced by the JPEG ones
	rm -f $(DESTDIR)$(DATADIR)/backgrounds/tiny-shell/tiny-shell-*.png
	cp -R data/. $(DESTDIR)$(DATADIR)/
	# the caches are optional: only where the tools are installed
	@if command -v gtk-update-icon-cache >/dev/null 2>&1; then \
	    gtk-update-icon-cache -q -t $(DESTDIR)$(DATADIR)/icons/hicolor || true; fi
	@if command -v update-desktop-database >/dev/null 2>&1; then \
	    update-desktop-database -q $(DESTDIR)$(DATADIR)/applications || true; fi

# tiny-lock-pwcheck is the only program that needs rights, and only where the
# system has no unix_chkpwd of its own (see doc/install.md). `make install` does
# not give them: this target does, as root. Linux reads the hash of the
# password as the group shadow, the BSD systems only as root.
PWCHECK_OWNER ?= $(shell [ -e /etc/shadow ] && echo root:shadow || echo root:wheel)
PWCHECK_MODE ?= $(shell [ -e /etc/shadow ] && echo 2755 || echo 4755)

install-setuid: install
	chown $(PWCHECK_OWNER) $(DESTDIR)$(BINDIR)/tiny-lock-pwcheck
	chmod $(PWCHECK_MODE) $(DESTDIR)$(BINDIR)/tiny-lock-pwcheck

uninstall:
	for p in $(INSTALLED_PROGS) $(SESSION_SCRIPT); do \
	    rm -f $(DESTDIR)$(BINDIR)/$$(basename $$p); done
	cd data && find . -type f | while read -r f; do \
	    rm -f "$(DESTDIR)$(DATADIR)/$$f"; done
	rm -f $(DESTDIR)$(DATADIR)/backgrounds/tiny-shell/tiny-shell-*.png

# what the build needs or can use, what of it is installed and what a build with
# the same variables would do with it
deps:
	@CXX="$(CXX)" REQUIRED_PKGS="$(REQUIRED_PKGS)" \
	    RANDR="$(RANDR)" XINERAMA="$(XINERAMA)" XCURSOR="$(XCURSOR)" \
	    LUA="$(LUA)" LUA_PKG="$(LUA_PKG)" LUA_BASE="$(LUA_BASE)" \
	    DBUS="$(DBUS)" PAM="$(PAM)" PAM_FOUND="$(PAM_FOUND)" \
	    CRYPT_LIBS="$(CRYPT_LIBS)" CRYPT_FOUND="$(CRYPT_FOUND)" tools/deps.sh

demo: $(DEMO)
	$(if $(DBUS_NOTICE),@echo "$(DBUS_NOTICE)")

help:
	@echo "make            build tiny-shell, its programs (tiny-settings, tiny-fonts, tiny-about, tiny-wallpaper, tiny-lock...)"
	@echo "make deps       print which libraries of the build are installed, and which the build would use"
	@echo "make layers     check that the widgets do not include the shell"
	@echo "make release    build small stripped programs into build-release"
	@echo "make install    install the programs and data/ (PREFIX=/usr/local, DESTDIR)"
	@echo "make install-setuid  install, and give tiny-lock-pwcheck the rights to read the hash of the password (root)"
	@echo "make uninstall  remove what install put there"
	@echo "make demo       build tiny-demo, the test application for window managers and shells"
	@echo "make examples   build the toolkit examples"
	@echo "make check      run the unit tests (against Xvfb)"
	@echo "make coverage   run the tests and print the coverage table"
	@echo "make asan       run the tests with AddressSanitizer and UBSan"
	@echo "make lint       static analysis with clang-tidy (lint-fast + lint-analyze)"
	@echo "make lint-fast  clang-tidy checks without the slow analyzer, all sources"
	@echo "make lint-analyze  clang-tidy analyzer (clang-analyzer-*), lib/ and src/"
	@echo "make cppcheck  second opinion on the sources (cppcheck)"
	@echo "make format     format the sources with clang-format"
	@echo "make clean      remove the build directories"
	@echo "Variables: CXX, CXXFLAGS, BUILD, DEBUG=1 (-Og -g), STRICT=1 (warnings are errors), RANDR=0 / XINERAMA=0 / XCURSOR=0 (no RandR / Xinerama / Xcursor),"
	@echo "           HARDEN=1 (hardening flags for a release build)"
	@echo "           LUA=auto|yes|no (Lua 5.3 or newer for the plugins of the panel)"
	@echo "           PAM=auto|yes|no (libpam for tiny-lock-auth), UNIX_CHKPWD=/path (the helper of PAM)"
	@echo "           DBUS=auto|yes|no (libdbus-1 for logind, the status icons of applications and videos)"

examples: $(EXAMPLES)

-include $(DEP)

# options.o is rebuilt when the version changes (the stamp changes only then)
ifneq (,$(TINY_VERSION))
$(BUILD)/lib/wm/options.o: override CXXFLAGS += -DTINY_SHELL_VERSION='"$(TINY_VERSION)"'
$(BUILD)/lib/wm/options.o: $(BUILD)/.version
endif

$(BUILD)/.version: FORCE
	@mkdir -p $(BUILD)
	@echo '$(TINY_VERSION)' | cmp -s - $@ || echo '$(TINY_VERSION)' > $@

FORCE:

$(BUILD)/%.o: %.cc | $(BUILD)/.pkg_check
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(WIDGET_LIB): $(WIDGET_OBJ)
	$(AR) rcs $@ $^

$(SHELL_LIB): $(SHELL_OBJ)
	$(AR) rcs $@ $^

$(DEMO_LIB): $(DEMO_OBJ)
	$(AR) rcs $@ $^

# tiny-demo does not link the shell: of its objects only the transport of D-Bus
$(DEMO): $(BUILD)/src/demo.o $(DEMO_LIB) $(DBUS_OBJ) $(WIDGET_LIB)
	$(CXX) $^ $(LDFLAGS) $(LDLIBS) -o $@

$(DEMO): override LDLIBS += $(DBUS_LIBS)

# tiny-shell is built from src/main.cc, tiny-fonts from src/fonts.cc,
# tiny-settings from src/settings.cc, tiny-about from src/about.cc,
# tiny-wallpaper from src/wallpaper.cc,
# the examples from examples/<name>.cc
$(TARGET): $(BUILD)/src/main.o $(LIB)
	$(CXX) $^ $(LDFLAGS) $(LDLIBS) -o $@

$(FONTS): $(BUILD)/src/fonts.o $(LIB)
	$(CXX) $^ $(LDFLAGS) $(LDLIBS) -o $@

$(SETTINGS): $(BUILD)/src/settings.o $(LIB)
	$(CXX) $^ $(LDFLAGS) $(LDLIBS) -o $@

$(ABOUT): $(BUILD)/src/about.o $(LIB)
	$(CXX) $^ $(LDFLAGS) $(LDLIBS) -o $@

$(WALLPAPER): $(BUILD)/src/wallpaper.o $(LIB)
	$(CXX) $^ $(LDFLAGS) $(LDLIBS) -o $@

# the program with the rights links only what it needs: no X libraries, no
# toolkit (that is why it does not use $(LIB) and $(LDLIBS))
$(LOCK_PWCHECK): $(BUILD)/src/lock_pwcheck.o $(BUILD)/lib/app/pwcheck.o \
    $(BUILD)/lib/app/lock_check.o
	$(CXX) $^ $(LDFLAGS) $(CRYPT_LIBS) -o $@

$(LOCK): $(BUILD)/src/lock.o $(LIB)
	$(CXX) $^ $(LDFLAGS) $(LDLIBS) -o $@

$(LOCK_AUTH): $(BUILD)/src/lock_auth.o $(LIB)
	$(CXX) $^ $(LDFLAGS) $(LDLIBS) $(PAM_LIBS) -o $@

$(EXAMPLES): %: %.o $(LIB)
	$(CXX) $^ $(LDFLAGS) $(LDLIBS) -o $@

# only the shell (and the tests of it) opens a connection to a bus
$(TARGET): override LDLIBS += $(DBUS_LIBS)

# PAM is used by tiny-lock-auth (lib/app/lock_pam.cc) and the example
$(BUILD)/lib/app/lock_pam.o: override CXXFLAGS += $(PAM_CXXFLAGS)
$(BUILD)/lib/app/lock_check.o: override CXXFLAGS += $(CHKPWD_CXXFLAGS)

# the password example asks PAM, when there is PAM (see PAM above)
$(BUILD)/examples/password.o: override CXXFLAGS += $(PAM_CXXFLAGS) $(CHKPWD_CXXFLAGS)
$(BUILD)/examples/password: override LDLIBS += $(PAM_LIBS)

$(BUILD)/.pkg_check: Makefile
	@mkdir -p $(BUILD)
	@printf "Checking packages $(PKGS)\t"
	@pkg-config --print-errors --exists $(PKGS) && printf "Ok\n"
	@touch $@

# Editor / language server configuration (generated, not in git)
.syntastic_cpp_config: $(BUILD)/.pkg_check
	@printf '%s\n' -I./lib -isystem ./lib/third_party $(PKG_CFLAGS) > $@

compile_flags.txt: $(BUILD)/.pkg_check
	@printf '%s\n' -xc++ -Wall -std=c++17 -I./lib -I./tests -isystem ./lib/third_party \
	    $(PKG_CFLAGS) > $@

# Tests (googletest), run with `make check`; they need an X server.
# Use XVFB_RUN= to run against the current $DISPLAY instead.
XVFB_RUN ?= xvfb-run -a

# googletest is a system header like Xlib: its warnings are not ours (it can be
# in /usr/pkg/include and the like, where the compiler does not know that)
ifndef DEPS_ONLY
GTEST_CFLAGS := $(subst -I,-isystem ,$(shell pkg-config --cflags gtest))
endif

# tests/ mirrors lib/: tests/wm/test_dock.cc covers lib/wm/dock.cc
TEST_WIDGET_SRC = $(wildcard tests/test_*.cc tests/image/test_*.cc)
TEST_SHELL_SRC = $(wildcard tests/wm/test_*.cc tests/xdg/test_*.cc \
    tests/app/test_*.cc tests/plugin/test_*.cc tests/dbus/test_*.cc)
TEST_DEMO_SRC = $(wildcard tests/demo/test_*.cc)
TEST_SRC = $(TEST_WIDGET_SRC) $(TEST_SHELL_SRC) $(TEST_DEMO_SRC)
TESTS = $(TEST_SRC:%.cc=$(BUILD)/%)
TESTS_WIDGET = $(TEST_WIDGET_SRC:%.cc=$(BUILD)/%)
TESTS_SHELL = $(TEST_SHELL_SRC:%.cc=$(BUILD)/%)
TESTS_DEMO = $(TEST_DEMO_SRC:%.cc=$(BUILD)/%)
TEST_OBJ = $(TEST_SRC:%.cc=$(BUILD)/%.o) $(BUILD)/tests/main.o
DEP += $(TEST_OBJ:.o=.d)

-include $(TEST_OBJ:.o=.d)

$(BUILD)/tests/%.o: override CXXFLAGS += $(GTEST_CFLAGS) -I./tests

# the tests of the widgets link the widgets only: they cannot need the shell
$(TESTS_WIDGET): %: %.o $(BUILD)/tests/main.o $(WIDGET_LIB)
	$(CXX) $^ $(LDFLAGS) $(shell pkg-config --libs gtest) $(LDLIBS) -o $@

# the tests of tiny-demo link what the program links
$(TESTS_DEMO): %: %.o $(BUILD)/tests/main.o $(DEMO_LIB) $(DBUS_OBJ) $(WIDGET_LIB)
	$(CXX) $^ $(LDFLAGS) $(shell pkg-config --libs gtest) $(LDLIBS) -o $@

$(TESTS_SHELL) $(TESTS_DEMO): override LDLIBS += $(DBUS_LIBS)

# crypt() is needed by what checks a password, libpam by what asks PAM
$(BUILD)/tests/app/test_lock_pam: override LDLIBS += $(PAM_LIBS)
$(BUILD)/tests/app/test_lock_auth: override LDLIBS += $(PAM_LIBS)
$(BUILD)/tests/app/test_pwcheck: override LDLIBS += $(CRYPT_LIBS)

$(TESTS_SHELL): %: %.o $(BUILD)/tests/main.o $(LIB)
	$(CXX) $^ $(LDFLAGS) $(shell pkg-config --libs gtest) $(LDLIBS) -o $@

# The widget toolkit must not include the shell (the layers of
# doc/developers/architecture.md), and tiny-demo only the widgets and D-Bus
layers:
	@! grep -nE '#include "(wm|xdg|app|plugin|dbus)/' lib/*.h lib/*.cc lib/image/*.h \
	    lib/image/*.cc || { echo "layers: the widgets include the shell" >&2; \
	    exit 1; }
	@! grep -nE '#include "(wm|xdg|app|plugin)/' lib/demo/*.h lib/demo/*.cc \
	    src/demo.cc || { echo "layers: tiny-demo includes the shell" >&2; \
	    exit 1; }

# the test of `make deps` runs make again; $(MAKE) in the recipe itself would
# make `make -n check` run all the tests
check: export TEST_MAKE = $(MAKE)
check: layers $(BUILD)/.gtest_check $(TESTS) $(TARGET) $(DEMO)
	@rc=0; for t in $(TESTS); do \
	    echo "running $$t"; $(XVFB_RUN) $$t || rc=1; done; \
	    echo "running tests/test_deps.sh"; \
	    MAKE="$$TEST_MAKE" CXX="$(CXX)" tests/test_deps.sh || rc=1; exit $$rc

$(BUILD)/.gtest_check: Makefile
	@mkdir -p $(BUILD)
	@printf "Checking packages gtest\t"
	@pkg-config --print-errors --exists gtest && printf "Ok\n"
	@touch $@

$(TESTS) $(TEST_OBJ): | $(BUILD)/.gtest_check

# Coverage is built into COV_DIR so it does not mix with normal objects.
# Needs xvfb-run and the gcov that matches the compiler: clang writes its own
# format, so llvm-cov is used for it (override with make coverage GCOV=...).
COV_DIR = build-cov
ifneq (,$(findstring clang,$(CXX_VERSION)))
GCOV ?= tools/run-tool.sh llvm-cov gcov
else
GCOV ?= gcov
endif

coverage:
	@rm -rf $(COV_DIR)
	@GTEST_BRIEF=1 $(MAKE) BUILD=$(COV_DIR) check -s \
	    CXXFLAGS="-g -O0 --coverage" LDFLAGS="--coverage"
	@for f in $(LIB_SRC); do $(GCOV) -n -o $(COV_DIR)/$$(dirname $$f) $$f; done 2>/dev/null | \
	    awk -F"'" '/^File/{f=$$2} /^Lines executed/{ \
	        if (f ~ /^lib\/([^\/]+\/)?[^\/]+\.cc$$/ && !(f in seen)) { \
	            seen[f]=1; split($$0, a, /[:% ]+/); \
	            n=a[5]; m=n-int(n*a[3]/100+0.5); \
	            names[++c]=f; stmts[c]=n; miss[c]=m; ts+=n; tm+=m}} \
	        END { \
	            line="--------------------------------------------------"; \
	            printf "\n%-32s %6s %6s %7s\n%s\n", "Name", "Stmts", "Miss", "Cover", line; \
	            for (i=1; i<=c; i++) \
	                printf "%-32s %6d %6d %6.0f%%\n", names[i], stmts[i], miss[i], \
	                    stmts[i] ? 100*(stmts[i]-miss[i])/stmts[i] : 100; \
	            printf "%s\n%-32s %6d %6d %6.0f%%\n", line, "TOTAL", ts, tm, \
	                ts ? 100*(ts-tm)/ts : 100}'

clean:
	@$(RM) -r $(BUILD) $(COV_DIR) $(ASAN_DIR) $(RELEASE_DIR)
	@$(RM) compile_flags.txt .syntastic_cpp_config

# Format the sources with clang-format (style in .clang-format).
# CLANG_FORMAT picks the tool, e.g. make format CLANG_FORMAT=clang-format-21.
CLANG_FORMAT ?= tools/run-tool.sh clang-format
FORMAT_FILES = $(filter-out lib/third_party/%,$(wildcard lib/*.cc lib/*.h \
    lib/*/*.cc lib/*/*.h)) $(wildcard src/*.cc examples/*.cc tests/*.cc \
    tests/*.h tests/*/*.cc)

format:
	$(CLANG_FORMAT) -i $(FORMAT_FILES)

# Static analysis with clang-tidy (checks in .clang-tidy); runs in parallel.
# CLANG_TIDY picks the tool, e.g. make lint CLANG_TIDY=clang-tidy-22.
CLANG_TIDY ?= tools/run-tool.sh clang-tidy
LINT_FLAGS = -std=c++17 -I./lib -isystem ./lib/third_party $(SYS_CFLAGS) \
    $(LUA_CFLAGS) $(LUA_DEFS) $(DBUS_CFLAGS) $(DBUS_DEFS)
LINT_SRC = $(LIB_SRC) $(wildcard src/*.cc examples/*.cc)
# The path-sensitive analyzer (clang-analyzer-*) takes over 90 % of the time,
# and by far the most on the googletest macros, so it runs only on the library
# and the programs; every other check runs on all the sources.
ANALYZE_SRC = $(LIB_SRC) $(wildcard src/*.cc)

lint: lint-fast lint-analyze

lint-fast: $(BUILD)/.pkg_check $(BUILD)/.gtest_check
	@printf '%s\n' $(LINT_SRC) | xargs -P $$(nproc) -I{} \
	    $(CLANG_TIDY) --quiet {} -- $(LINT_FLAGS)
	@printf '%s\n' $(TEST_SRC) | xargs -P $$(nproc) -I{} \
	    $(CLANG_TIDY) --quiet {} -- $(LINT_FLAGS) \
	    $(GTEST_CFLAGS) -I./tests

lint-analyze: $(BUILD)/.pkg_check
	@printf '%s\n' $(ANALYZE_SRC) | xargs -P $$(nproc) -I{} \
	    $(CLANG_TIDY) --quiet '--checks=-*,clang-analyzer-*' {} -- $(LINT_FLAGS)

# A second opinion next to clang-tidy, part of CI and of the pre-push hook.
# The tests are left out (cppcheck does not know the googletest macros) and so
# are the examples (each one is a program of its own, the same class names
# look like a violation of the one definition rule to it). Suppressed on
# purpose, project wide:
#   useStlAlgorithm       raw loops are clearer for the readers learning Xlib
#   shadowFunction        names like `frame` and `error` are the natural ones
#   functionStatic        members stay members to keep the interface uniform
#   constParameterCallback  Xlib callbacks have a fixed signature
CPPCHECK ?= cppcheck
CPPCHECK_FLAGS = --enable=warning,style,performance,portability --std=c++17 \
    -I lib --inline-suppr --quiet --error-exitcode=1 \
    --suppress=useStlAlgorithm --suppress=shadowFunction \
    --suppress=functionStatic --suppress=constParameterCallback

cppcheck:
	$(CPPCHECK) $(CPPCHECK_FLAGS) lib src

# Run all the tests with AddressSanitizer and UndefinedBehaviorSanitizer, built
# into build-asan. Leaks that are accepted for now are in tools/lsan.supp.
ASAN_DIR = build-asan
SANITIZE = -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer

SYMBOLIZER := $(firstword $(shell command -v llvm-symbolizer 2>/dev/null) \
    $(shell tools/newest.sh /usr/bin/llvm-symbolizer-[0-9]*))

asan:
	@ASAN_SYMBOLIZER_PATH=$(SYMBOLIZER) UBSAN_OPTIONS=print_stacktrace=1 \
	    ASAN_OPTIONS=fast_unwind_on_malloc=0 \
	    LSAN_OPTIONS=suppressions=$(CURDIR)/tools/lsan.supp:print_suppressions=0 \
	    $(MAKE) -j$$(nproc) BUILD=$(ASAN_DIR) check \
	    CXXFLAGS="-g -O1 $(SANITIZE)" LDFLAGS="$(SANITIZE)"
