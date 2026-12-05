#pragma once

#include <X11/Xlib.h>

#include <memory>
#include <string>

#include "dbus/bus.h"
#include "timers.h"
#include "wm/status_area.h"
#include "wm/status_notifier.h"
#include "wm/status_tray.h"
#include "wm/symbolic_icons.h"
#include "xdg/application_index.h"
#include "xdg/icon_theme.h"

namespace tiny::wm {

class Panel;

/**
 * @short The theme where the named icons of the status icons are looked for.
 *
 * Adwaita, from the XDG directories of the environment and `local_share`,
 * which is searched also when `$XDG_DATA_DIRS` does not list it.
 */
std::unique_ptr<xdg::IconTheme>
tray_icon_theme(const std::string& local_share = xdg::local_share_dir);

/**
 * @short The status icons of the session bus (StatusNotifierItem) in the
 * panel.
 *
 * While they are shown the shell is the `org.kde.StatusNotifierWatcher`. The
 * named icons of the applications are looked for in the Adwaita theme, its
 * parents, hicolor and the pixmap directories (see tray_icon_theme).
 */
class SessionStatus : public StatusArea {
  public:
    //! The panel, the icons and the timers must live longer; the bus uses the
    //! event loop of them and may be shared with other services
    SessionStatus(std::shared_ptr<tiny::dbus::Bus> bus, Panel& panel,
                  ::Window root, SymbolicIcons& symbols, tiny::Timers& timers);

    ~SessionStatus() override;

    void show(bool wanted) override;
    void set_screen(const tiny::Rect& area) override;
    void restyle() override;
    void close_menu() override;
    size_t size() const override { return tray ? tray->size() : 0; }

  private:
    std::shared_ptr<tiny::dbus::Bus> bus;
    Panel& panel;
    ::Window root;
    SymbolicIcons& symbols;
    tiny::Timers& timers;
    tiny::Rect screen = {0, 0, 0, 0};
    std::unique_ptr<StatusNotifier> notifier; //!< null: nothing is shown
    std::unique_ptr<StatusTray> tray;         //!< goes before the notifier
};

} // namespace tiny::wm
