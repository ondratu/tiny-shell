#pragma once

#include <cstddef>

#include "widget.h"

namespace tiny::wm {

/**
 * @short The place in the panel for the status icons of applications, besides
 * the XEMBED tray.
 *
 * It is `SessionStatus`, the icons of the session bus. The manager knows only
 * this, so a build without D-Bus links none of it.
 */
class StatusArea {
  public:
    StatusArea() = default;
    virtual ~StatusArea() = default;

    StatusArea(const StatusArea&) = delete;
    StatusArea& operator=(const StatusArea&) = delete;

    //! Show the icons, put at the end of the panel again when they are shown
    //! already, or show none at all
    virtual void show(bool wanted) = 0;

    //! The monitor of the panel
    virtual void set_screen(const tiny::Rect& area) = 0;

    //! The colors changed
    virtual void restyle() = 0;

    //! Close a menu of an icon
    virtual void close_menu() = 0;

    //! The icons that are shown
    virtual size_t size() const = 0;
};

} // namespace tiny::wm
