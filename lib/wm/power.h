#pragma once

#include <filesystem>
#include <string>

namespace tiny::wm {

//! The system the shell is built for, as far as the power commands differ
enum class System { Linux, FreeBsd, OpenBsd, NetBsd, DragonFly, Other };

//! What the main menu can do with the computer besides the session
enum class PowerAction { Reboot, PowerOff, Suspend, Hibernate };

constexpr PowerAction power_actions[] = {
        PowerAction::Reboot, PowerAction::PowerOff, PowerAction::Suspend,
        PowerAction::Hibernate};

//! The method of `org.freedesktop.login1.Manager` that does it: "Reboot",
//! "PowerOff", "Suspend" or "Hibernate"
const char* power_method(PowerAction action);

//! The commands of the main menu that stop or pause the computer; an empty one
//! means the system has no command that can be used by default
struct PowerCommands {
    std::string reboot;
    std::string poweroff;
    std::string suspend;
    std::string hibernate;
};

//! The system of this build
System build_system();

//! The usual commands of a system, see doc/configuration.md
PowerCommands default_power_commands(System system);

/**
 * @short The defaults of `[commands]` on this computer.
 *
 * Those of `default_power_commands()`; on Linux a computer without systemd, or
 * whose kernel does not offer the state (`/sys/power/state`), has no suspend or
 * hibernate command. `root` is where the files are looked for.
 */
PowerCommands system_power_commands(System system = build_system(),
                                    const std::filesystem::path& root = "/");

/**
 * @short Why the command can't be started, "" when nothing speaks against it.
 *
 * Only a command that starts with an absolute path is looked at: a user who is
 * not in the group that may run `/sbin/shutdown` learns it before the programs
 * are asked to close.
 */
std::string command_problem(const std::string& command);

} // namespace tiny::wm
