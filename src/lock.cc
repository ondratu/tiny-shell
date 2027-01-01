// tiny-lock: the screen lock.
//
// It covers the screen, holds the keyboard and the pointer and asks for the
// password of the user (the password of the system, there is none of
// tiny-shell). It does not check the password: tiny-lock-auth does, in a
// process of its own. It has no privileges. The rules are in TODO-LOCK.md.
//
//   tiny-lock [--probe]
//
// --probe only checks that the password can be checked. The configuration
// ([lock] in the file of tiny-shell) is read here and handed to
// tiny-lock-auth, which is next to this program.
//
// Exit status: 0 the screen was unlocked, 1 it could not be locked (no way to
// check the password, another program holds the keyboard...) and the screen
// was left alone, which tiny-shell does not try again. A death by a signal or
// another status (an error after the screen was locked ends with 3) is a crash
// of the lock, which tiny-shell starts again.

#include <X11/Xlib.h>

#include <clocale>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#include <exception>
#include <string>
#include <vector>

#include "app/app_colors.h"
#include "app/command_line.h"
#include "app/lock_arguments.h"
#include "app/lock_auth.h"
#include "app/lock_check.h"
#include "app/lock_screen.h"
#include "display.h"
#include "theme.h"
#include "wm/config.h"
#include "wm/options.h"

namespace {

constexpr int cant_lock = 1;
//! An error after the screen is locked: not 1, which says "do not try again"
constexpr int failed_while_locked = 3;

// An error of X must not end the lock with the status 1 (Xlib's exit()): a
// crash is started again, and a failed request is not worth a crash
int on_x_error(Display*, XErrorEvent* event)
{
    fprintf(stderr, "tiny-lock: X error %d of request %d\n", event->error_code,
            event->request_code);
    return 0;
}

int on_x_io_error(Display*)
{
    _exit(failed_while_locked); // the connection is gone, nothing is left to do
}

void usage(const char* program)
{
    fprintf(stderr,
            "usage: %s [--probe]\nLocks the screen until the password of "
            "the user is typed.\nDocumentation: " TINY_DOC_URL "lock.html\n",
            program);
}

} // namespace

int main(int argc, char** argv)
{
    const tiny::app::LockAction action = tiny::app::parse_lock_arguments(
            tiny::app::arguments_of(argc, argv));
    if (action == tiny::app::LockAction::Help ||
        action == tiny::app::LockAction::Error) {
        usage(argv[0]);
        return action == tiny::app::LockAction::Help ? EXIT_SUCCESS : cant_lock;
    }
    const bool probe = action == tiny::app::LockAction::Probe;
    setlocale(LC_CTYPE, "");
    setlocale(LC_TIME, ""); // the names of the days and the months
    signal(SIGPIPE, SIG_IGN);

    const tiny::wm::Config config =
            tiny::app::load_user_config(argv[0], stderr);

    // what tiny-lock-auth is told (it is next to this program)
    const std::vector<std::string> command =
            tiny::app::lock_auth_command(argv[0], config);

    // Fail closed: if the password can't be checked, nothing is locked,
    // because the screen could not be unlocked
    std::vector<std::string> probing = command;
    probing.emplace_back("--probe");
    if (tiny::app::run_to_end(probing) != 0) {
        fprintf(stderr,
                "%s: the screen is not locked, the password can't be checked "
                "(run %s --probe)\n",
                argv[0], probing.front().c_str());
        return cant_lock;
    }
    if (probe) {
        return EXIT_SUCCESS;
    }

    bool locked = false;
    try {
        tiny::Display::init();
        XSetErrorHandler(on_x_error);
        XSetIOErrorHandler(on_x_io_error);
        tiny::theme.set_font_size(config.font_size);
        tiny::theme.scale(config.scale);
        tiny::theme.set_font(config.font);
        tiny::theme.set_font_style(config.font_style);
        tiny::theme.set_variant(tiny::look_variant(
                config.lock_style,
                tiny::app::variant_in_use(tiny::get_display(),
                                          XDefaultScreen(tiny::get_display()),
                                          config.style)));
        tiny::theme.init();
        int status = EXIT_SUCCESS;
        {
            const tiny::app::LockOptions options =
                    tiny::app::lock_options_of(config);
            tiny::app::LockScreen screen(tiny::get_display(), command,
                                         tiny::app::user_full_name(), options);
            if (screen.lock()) {
                locked = true;
                screen.run();
            } else {
                fprintf(stderr,
                        "%s: the screen is not locked, another program holds "
                        "the keyboard or the pointer\n",
                        argv[0]);
                status = cant_lock;
            }
        }
        tiny::theme.release(); // before the display is closed
        return status;
    } catch (const std::exception& e) {
        fprintf(stderr, "%s: %s\n", argv[0], e.what());
        return locked ? failed_while_locked : cant_lock;
    }
}
