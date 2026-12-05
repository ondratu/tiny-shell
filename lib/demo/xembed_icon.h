#pragma once

#include <X11/Xlib.h>

#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include "button.h"
#include "demo/registry.h"
#include "demo/tray_menu.h"
#include "timers.h"

namespace tiny::demo {

/**
 * @short A tray icon of the System Tray Protocol, embedded as XEMBED says.
 *
 * The window asks the owner of `_NET_SYSTEM_TRAY_S<screen>` to be docked. It
 * uses the visual of `_NET_SYSTEM_TRAY_VISUAL`, and shows the background of
 * the tray where it does not draw. The left and the middle button are told as
 * events, the right one opens the menu. Events: `tray.activated`, `tray.menu`
 * and, when the icon goes without a command, `tray.removed`, all with `kind`
 * "xembed". The events of the window come through the handlers of the
 * toolkit, so the loop of the program serves it.
 */
class XEmbedIcon {
  public:
    //! The timers must live longer
    XEmbedIcon(tiny::Timers& timers, Emit emit);
    ~XEmbedIcon();

    XEmbedIcon(const XEmbedIcon&) = delete;
    XEmbedIcon& operator=(const XEmbedIcon&) = delete;

    void add(const Done& done);
    void remove(const Done& done);

    bool active() const { return shown; }

    //! The window of the icon, `None` while there is none
    ::Window get_window() const;
    //! The button of the entry of the open menu, null when there is none
    const tiny::LabelButton* menu_button(int entry) const;

    static constexpr int size = 24;
    //! How long `add` waits for the tray
    static constexpr std::chrono::milliseconds patience{3000};

  private:
    struct Icon;

    //! Make the window for the tray whose selection `owner` owns
    void make(::Window owner);
    void listen();
    //! What the tray made of the icon
    void settle(::Window owner, const Done& done);
    //! Destroy the window, later
    void withdraw();
    //! The icon goes without a command: `by` says what took it. While it is
    //! added, the command tells that instead of an event.
    void lose(const std::string& by);
    void draw();
    void pressed(const XButtonEvent& e);
    void open_menu(int x, int y);
    void chosen(int entry);
    Json about() const;

    tiny::Timers& timers;
    Emit emit;
    TrayMenu menu;
    std::unique_ptr<Icon> icon; //!< null while there is none
    //! To be destroyed: later, the function that gives one up may be its own
    std::vector<std::unique_ptr<Icon>> retired;
    tiny::Timers::Id cleanup = 0;
    std::string lost; //!< what took the icon while it was added
    bool shown = false;
    bool busy = false; //!< `add` waits
};

} // namespace tiny::demo
