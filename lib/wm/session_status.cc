#include "wm/session_status.h"

#include <cstdlib>
#include <utility>

#include "object.h"
#include "wm/shell_theme.h"

namespace tiny::wm {

std::unique_ptr<xdg::IconTheme> tray_icon_theme(const std::string& local_share)
{
    const char* data_home = getenv("XDG_DATA_HOME");
    const char* home = getenv("HOME");
    const std::string with_local =
            xdg::data_dirs_with(getenv("XDG_DATA_DIRS"), local_share);
    const char* data_dirs = with_local.empty() ? nullptr : with_local.c_str();
    return std::make_unique<xdg::IconTheme>(
            xdg::icon_dirs(data_home, data_dirs, home),
            xdg::pixmap_dirs(data_home, data_dirs, home), "Adwaita");
}

SessionStatus::SessionStatus(std::shared_ptr<tiny::dbus::Bus> bus_arg,
                             Panel& panel_arg, ::Window root_arg,
                             SymbolicIcons& symbols_arg,
                             tiny::Timers& timers_arg):
    bus(std::move(bus_arg)),
    panel(panel_arg),
    root(root_arg),
    symbols(symbols_arg),
    timers(timers_arg)
{
    bus->on_closed = [] {
        tiny::error("The session bus is gone, there are no status icons of "
                    "applications and a video can't keep the display on");
    };
}

SessionStatus::~SessionStatus() = default;

void SessionStatus::show(bool wanted)
{
    // the icons are made again, to be at their place in the panel; the
    // watcher stays, so the programs need not register again
    tray.reset();
    if (!wanted) {
        notifier.reset();
        return;
    }
    if (!notifier) {
        notifier =
                std::make_unique<StatusNotifier>(*bus, shell_theme.tray_icon);
        notifier->on_refused = [](const std::string& problem) {
            if (problem.empty()) {
                tiny::error("Another StatusNotifierWatcher runs, there are no "
                            "status icons of applications");
            } else {
                tiny::error("There are no status icons of applications: %s",
                            problem.c_str());
            }
        };
    }
    tray = std::make_unique<StatusTray>(panel, root, *notifier, symbols, timers,
                                        [] { return tray_icon_theme(); });
    tray->set_screen(screen);
}

void SessionStatus::set_screen(const tiny::Rect& area)
{
    screen = area;
    if (tray) {
        tray->set_screen(area);
    }
}

void SessionStatus::restyle()
{
    if (tray) {
        tray->restyle();
    }
}

void SessionStatus::close_menu()
{
    if (tray) {
        tray->close_menu();
    }
}

} // namespace tiny::wm
