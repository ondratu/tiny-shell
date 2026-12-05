#include "demo/program.h"

#include <exception>
#include <functional>
#include <optional>
#include <ostream>

#include "demo/features.h"
#include "demo/main_window.h"
#include "demo/runner.h"
#include "display.h"
#include "theme.h"

namespace tiny::demo {

namespace {

constexpr int exit_passed = 0;
constexpr int exit_wrong = 2;
constexpr int exit_no_display = 3;

constexpr const char* usage =
        "usage: tiny-demo                 the window\n"
        "       tiny-demo --run SCRIPT    run the commands, then end\n"
        "       tiny-demo list            the commands and their arguments\n"
        "  --strict    a command that is not supported counts as failed\n"
        "A script has one command a line or separated by \";\", e.g.\n"
        "       tiny-demo --run 'wm info; sleep 1'\n"
        "Every command gives one line of JSON, also one that a button of the\n"
        "window ran. Exit status: 0 all passed,\n"
        "1 a check failed, 2 a wrong command, 3 no display or no font.\n";

//! The fonts of the theme while it lives; closed before the display is
struct ThemeFonts {
    ThemeFonts() { tiny::theme.init(); }
    ~ThemeFonts() { tiny::theme.release(); }
    ThemeFonts(const ThemeFonts&) = delete;
    ThemeFonts& operator=(const ThemeFonts&) = delete;
};

//! The window, with a script when the options have one; the display and the
//! fonts of the theme are open
int serve(const Options& options,
          const std::function<void(const std::string&)>& print,
          const BusConnect& connect)
{
    Features program(tiny::get_display(), connect);
    MainWindow window(
            tiny::get_display(), program.rows(),
            [&program, &print](const std::string& command, const Done& done) {
                program.click(command, print, done);
            });
    program.loop.add(window);
    program.dialogs.set_parent(window.get_window());
    program.repaint = [&program, &window] {
        window.restyle();
        program.dialogs.restyle();
    };
    program.on_event = [&print, &window](const std::string& event,
                                         const Json& data) {
        print(event_line(event, data));
        window.tell(event, data);
    };
    window.show();

    if (options.mode != Options::Mode::Run) {
        program.loop.run_until([&window] {
            window.sync();
            return !window.is_running();
        });
        return exit_passed;
    }
    Runner runner(program.registry, print, options.strict);
    runner.load(options.script);
    runner.start({});
    program.loop.run_until([&runner, &window] {
        window.sync();
        return runner.done() || !window.is_running();
    });
    runner.abort("the window was closed");
    return runner.exit_status();
}

} // namespace

bool parse_options(const std::vector<std::string>& args, Options& options,
                   std::string& error)
{
    options = {};
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (arg == "--help" || arg == "-h") {
            options.mode = Options::Mode::Help;
            return true;
        }
        if (arg == "--strict") {
            options.strict = true;
            continue;
        }
        if (arg != "--run" && arg != "list") {
            error = "unknown argument '" + arg + "'";
            return false;
        }
        if (options.mode != Options::Mode::Window) {
            error = "one of --run and list, once";
            return false;
        }
        if (arg == "list") {
            options.mode = Options::Mode::List;
            continue;
        }
        if (i + 1 == args.size()) {
            error = "--run needs a script";
            return false;
        }
        options.mode = Options::Mode::Run;
        options.script = args[++i];
    }
    return true;
}

int run_program(const std::vector<std::string>& args, std::ostream& out,
                std::ostream& err, const BusConnect& connect)
{
    Options options;
    std::string error;
    if (!parse_options(args, options, error)) {
        err << "tiny-demo: " << error << "\n" << usage;
        return exit_wrong;
    }
    if (options.mode == Options::Mode::Help) {
        out << usage;
        return exit_passed;
    }

    const auto print = [&out](const std::string& line) {
        out << line << '\n';
        out.flush(); // a script that reads must not wait
    };
    if (options.mode != Options::Mode::Window) {
        // no display is needed to list the commands or to find a wrong one
        const Features program(nullptr);
        if (options.mode == Options::Mode::List) {
            out << program.registry.listing();
            return exit_passed;
        }
        Runner check(program.registry, print, options.strict);
        if (!check.load(options.script)) {
            return check.exit_status();
        }
    }

    std::optional<ThemeFonts> fonts;
    try {
        if (tiny::Display::live_serial() == 0) {
            tiny::Display::init();
        }
        fonts.emplace();
    } catch (const std::exception& e) {
        err << "tiny-demo: " << e.what() << "\n";
        return exit_no_display;
    }
    return serve(options, print, connect);
}

} // namespace tiny::demo
