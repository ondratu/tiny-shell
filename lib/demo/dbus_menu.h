#pragma once

#include <cstdint>
#include <functional>

#include "dbus/message.h"
#include "demo/tray_menu.h"

namespace tiny::demo {

/**
 * @short The side of the application of `com.canonical.dbusmenu`: answers
 * the calls to the object of the menu of a status icon.
 *
 * A click that the other side reports is given to `clicked`, which must not
 * destroy the menu at once: the reply is still to be made.
 */
class DbusMenu {
  public:
    static constexpr const char* interface = "com.canonical.dbusmenu";

    DbusMenu(const TrayMenu& menu_arg, std::function<void(int id)> clicked_arg):
        menu(menu_arg), clicked(std::move(clicked_arg))
    {}

    tiny::dbus::Message answer(const tiny::dbus::Message& call);

    //! The entries changed: the signals that say so, for the object at `path`
    std::vector<tiny::dbus::Message> changed(const std::string& path);

  private:
    tiny::dbus::Message layout(const tiny::dbus::Message& call) const;
    void event(int id, const std::string& kind);

    const TrayMenu& menu;
    std::function<void(int id)> clicked;
    uint32_t revision = 1;
};

} // namespace tiny::demo
