#include "wm/session_status.h"

#include <cstdlib>
#include <utility>

#include "object.h"
#include "wm/shell_theme.h"
#include "xdg/dirs.h"
#include "xdg/icon_theme.h"

namespace tiny::wm {

SessionStatus::SessionStatus(std::unique_ptr<tiny::dbus::Bus> bus_arg,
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
                    "applications");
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
    tray = std::make_unique<StatusTray>(
            panel, root, *notifier, symbols, timers, [] {
                const char* data_home = getenv("XDG_DATA_HOME");
                const char* data_dirs = getenv("XDG_DATA_DIRS");
                const char* home = getenv("HOME");
                return std::make_unique<xdg::IconTheme>(
                        xdg::icon_dirs(data_home, data_dirs, home),
                        xdg::pixmap_dirs(data_home, data_dirs, home),
                        "Adwaita");
            });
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
