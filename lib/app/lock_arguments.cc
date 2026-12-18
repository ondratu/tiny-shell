#include "app/lock_arguments.h"

#include <chrono>

#include "spawn.h"

namespace tiny::app {

LockAction parse_lock_arguments(const std::vector<std::string>& args)
{
    LockAction action = LockAction::Lock;
    for (const std::string& arg : args) {
        if (arg == "--probe") {
            action = LockAction::Probe;
        } else {
            return arg == "--help" ? LockAction::Help : LockAction::Error;
        }
    }
    return action;
}

std::vector<std::string> lock_auth_command(const std::string& program,
                                           const wm::Config& config)
{
    std::vector<std::string> command = {
            sibling_program(program.c_str(), "tiny-lock-auth"), "--method",
            config.lock_auth, "--service", config.lock_pam_service};
    if (!config.lock_checker.empty()) {
        command.insert(command.end(), {"--checker", config.lock_checker});
    }
    if (!config.lock_pwcheck.empty()) {
        command.insert(command.end(), {"--pwcheck", config.lock_pwcheck});
    }
    return command;
}

LockOptions lock_options_of(const wm::Config& config)
{
    // the date is the one of the panel, without its time
    LockOptions options;
    options.date_format = date_format_of(config.clock_format);
    // the lock goes black when the display would go off, as the window of the
    // shell does when it is not locked (some X servers do nothing for DPMS)
    if (config.display_off_minutes > 0) {
        options.blank_after = std::chrono::minutes(config.display_off_minutes);
        options.from_last_input = true;
    }
    return options;
}

} // namespace tiny::app
