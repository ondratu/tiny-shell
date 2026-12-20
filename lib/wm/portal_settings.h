#pragma once

#include <memory>
#include <string>

#include "dbus/bus.h"
#include "style.h"

namespace tiny::wm {

/**
 * @short The backend `org.freedesktop.impl.portal.Settings` of the desktop
 * portal, with the setting `org.freedesktop.appearance` `color-scheme`.
 *
 * The programs that ask the portal (`org.freedesktop.portal.Settings`)
 * whether the user wants a dark or a light look follow its signal
 * `SettingChanged`; libadwaita does so on every system and takes the look from
 * nowhere else. The toolkits of the plain X11 programs take it from XSETTINGS
 * instead (`XSettings`). The value is the variant of the theme of the shell: 1
 * for the dark one, 2 for the light one.
 *
 * `xdg-desktop-portal` is the portal itself; it finds this backend by the files
 * `tiny-shell.portal` and `tiny-shell-portals.conf` (see
 * `data/xdg-desktop-portal/`) and relays it. Where it is not installed the
 * shell is the portal: it takes `org.freedesktop.portal.Desktop` and answers
 * `Settings` itself. A portal that runs, or that the bus can start, is never
 * taken over: it has the file chooser and more to do.
 *
 * Without the name of the backend (another backend of the same name runs) a
 * message says so.
 */
class PortalSettings {
  public:
    //! The setting that is published, and its values
    static constexpr const char* appearance = "org.freedesktop.appearance";
    static constexpr const char* color_scheme = "color-scheme";
    static constexpr unsigned dark = 1;
    static constexpr unsigned light = 2;

    //! The value of `color-scheme` for a variant
    static unsigned color_scheme_of(Variant variant)
    {
        return variant == Variant::Dark ? dark : light;
    }

    //! Take the name on `bus`; `variant` is the look that is in use now
    PortalSettings(std::shared_ptr<tiny::dbus::Bus> bus, Variant variant);

    //! Gives the name back
    ~PortalSettings();

    PortalSettings(const PortalSettings&) = delete;
    PortalSettings& operator=(const PortalSettings&) = delete;

    //! The look has changed: tell the portal (nothing when it is the same)
    void set_variant(Variant variant);

    Variant get_variant() const { return current; }

  private:
    void take_portal();
    tiny::dbus::Message on_call(const tiny::dbus::Message& call) const;
    tiny::dbus::Message read(const tiny::dbus::Message& call) const;
    tiny::dbus::Message read_all(const tiny::dbus::Message& call) const;
    tiny::dbus::Message property(const tiny::dbus::Message& call) const;

    std::shared_ptr<tiny::dbus::Bus> bus;
    tiny::dbus::Scope scope;
    Variant current;
    bool portal = false; //!< the shell is `org.freedesktop.portal.Desktop`
};

} // namespace tiny::wm
