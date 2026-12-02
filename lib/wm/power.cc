#include "wm/power.h"

#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <fstream>
#include <sstream>
#include <system_error>

namespace tiny::wm {

const char* power_method(PowerAction action)
{
    switch (action) {
        case PowerAction::Reboot:
            return "Reboot";
        case PowerAction::PowerOff:
            return "PowerOff";
        case PowerAction::Suspend:
            return "Suspend";
        case PowerAction::Hibernate:
            break;
    }
    return "Hibernate";
}

System build_system()
{
#ifdef __linux__
    return System::Linux;
#elif defined(__FreeBSD__)
    return System::FreeBsd;
#elif defined(__OpenBSD__)
    return System::OpenBsd;
#elif defined(__NetBSD__)
    return System::NetBsd;
#elif defined(__DragonFly__)
    return System::DragonFly;
#else
    return System::Other;
#endif
}

PowerCommands default_power_commands(System system)
{
    // without systemd the members of a group may run shutdown (operator,
    // _shutdown on OpenBSD), so neither sudo nor doas is needed
    PowerCommands rv{"/sbin/shutdown -r now", "/sbin/shutdown -p now", "", ""};
    switch (system) {
        case System::FreeBsd:
            rv.suspend = "/usr/sbin/zzz";
            break;
        case System::OpenBsd:
            rv.suspend = "/usr/sbin/zzz"; // both need apmd
            rv.hibernate = "/usr/sbin/ZZZ";
            break;
        case System::NetBsd: // only root may set hw.acpi.sleep.state
        case System::DragonFly:
            break;
        case System::Linux:
        case System::Other:
            rv = {"systemctl reboot", "systemctl poweroff", "systemctl suspend",
                  "systemctl hibernate"};
            break;
    }
    return rv;
}

namespace {

//! The words of the file, "" when it can't be read
std::string words_of(const std::filesystem::path& file)
{
    std::ifstream in(file);
    std::string rv = " ";
    std::string word;
    while (in >> word) {
        rv += word + " ";
    }
    return rv;
}

} // namespace

PowerCommands system_power_commands(System system,
                                    const std::filesystem::path& root)
{
    PowerCommands rv = default_power_commands(system);
    if (system != System::Linux) {
        return rv;
    }
    std::error_code error;
    // what sd_booted(3) looks at
    const bool systemd =
            std::filesystem::is_directory(root / "run/systemd/system", error);
    const std::string states = words_of(root / "sys/power/state");
    const auto offers = [&states](const char* state) {
        return states.find(std::string(" ") + state + " ") != std::string::npos;
    };
    if (!systemd || !(offers("mem") || offers("standby") || offers("freeze"))) {
        rv.suspend.clear();
    }
    if (!systemd || !offers("disk")) {
        rv.hibernate.clear();
    }
    return rv;
}

std::string command_problem(const std::string& command)
{
    const size_t start = command.find_first_not_of(" \t");
    if (start == std::string::npos || command[start] != '/') {
        return "";
    }
    const size_t end = command.find_first_of(" \t", start);
    const std::string program =
            command.substr(start, end == std::string::npos ? end : end - start);
    // a path with quotes or the like is the business of the shell
    if (program.find_first_of("\"'\\$`;|&<>*?[") != std::string::npos) {
        return "";
    }
    std::error_code error;
    if (std::filesystem::is_directory(program, error)) { // "x" to access()
        return std::string("can't be started: ") + strerror(EISDIR);
    }
    if (access(program.c_str(), X_OK) == 0) {
        return "";
    }
    return std::string("can't be started: ") + strerror(errno);
}

} // namespace tiny::wm
