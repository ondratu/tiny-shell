#pragma once

#include <functional>
#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

#include "dbus/bus.h"
#include "fd_watch.h"
#include "timers.h"

namespace tiny::demo {

//! Makes the connection to the session bus, served by the event loop of the
//! program; null with the reason in `error`
using BusConnect = std::function<std::unique_ptr<tiny::dbus::Bus>(
        tiny::Timers& timers, tiny::FdWatch& watches, std::string& error)>;

//! What the command line of tiny-demo asks for
struct Options {
    enum class Mode { Window, Run, List, Help };

    Mode mode = Mode::Window;
    std::string script;  //!< of `--run`
    bool strict = false; //!< "unsupported" counts as failed
};

//! False with the reason in `error` for a wrong command line
bool parse_options(const std::vector<std::string>& args, Options& options,
                   std::string& error);

/**
 * @short The program tiny-demo.
 *
 * `args` are the arguments of the command line without the name of the
 * program. The replies go to `out`, what is wrong with the program itself to
 * `err`. It opens the display when it needs one and none is open. Returns the
 * exit status: 0 all passed, 1 a check failed, 2 a wrong command line or
 * script, 3 no display or no font. Without `connect` the session bus is the one of the
 * environment.
 */
int run_program(const std::vector<std::string>& args, std::ostream& out,
                std::ostream& err, const BusConnect& connect = {});

} // namespace tiny::demo
