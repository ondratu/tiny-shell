#pragma once

#include <string>
#include <vector>

#include "app/lock_screen.h"
#include "wm/config.h"

namespace tiny::app {

//! What the command line of `tiny-lock` asks for
enum class LockAction {
    Lock,  //!< lock the screen
    Probe, //!< `--probe`: only say whether the password can be checked
    Help,  //!< `--help`
    Error, //!< an argument that is not known
};

LockAction parse_lock_arguments(const std::vector<std::string>& args);

/**
 * @short The command that runs `tiny-lock-auth` for the lock: the program
 * next to `program` and what `[lock]` of the configuration says about the way
 * to check the password.
 */
std::vector<std::string> lock_auth_command(const std::string& program,
                                           const wm::Config& config);

/// What the configuration says about the look of the lock and its blanking
LockOptions lock_options_of(const wm::Config& config);

} // namespace tiny::app
