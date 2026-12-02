#ifndef TINY_HAVE_DBUS

#include "dbus/connect.h"

namespace tiny::dbus {

// The build without D-Bus (DBUS=no, or libdbus-1 was not found): there is no
// bus to connect to.

bool available()
{
    return false;
}

std::unique_ptr<Transport> open_transport(const std::string&, tiny::Timers&,
                                          tiny::FdWatch&, std::string* error)
{
    if (error != nullptr) {
        *error = "this build has no D-Bus (see DBUS in the Makefile)";
    }
    return nullptr;
}

} // namespace tiny::dbus

#endif // TINY_HAVE_DBUS
