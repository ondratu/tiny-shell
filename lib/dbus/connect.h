#pragma once

#include <memory>
#include <string>

#include "dbus/bus.h"
#include "dbus/transport.h"
#include "fd_watch.h"
#include "timers.h"

namespace tiny::dbus {

enum class BusType { Session, System };

//! Whether the program was built with D-Bus (libdbus-1, see `DBUS` in the
//! Makefile)
bool available();

/**
 * @short The address of a bus, "" when there is none.
 *
 * `address` and `runtime_dir` are the values of the variables
 * (`DBUS_SESSION_BUS_ADDRESS` or `DBUS_SYSTEM_BUS_ADDRESS`, and
 * `XDG_RUNTIME_DIR`), null or empty means unset. Without the variable the
 * session bus is the socket `bus` of the runtime directory, when it is there,
 * and the system bus is at its usual place.
 */
std::string bus_address(BusType type, const char* address,
                        const char* runtime_dir);

/**
 * @short A transport to the bus at `address`, served by the event loop.
 *
 * Null with the reason in `error` when it can't be reached, or without D-Bus.
 * `timers` and `watches` must live longer than the transport.
 */
std::unique_ptr<Transport> open_transport(const std::string& address,
                                          tiny::Timers& timers,
                                          tiny::FdWatch& watches,
                                          std::string* error);

//! The bus of the type, as the environment says; null with the reason in
//! `error`
std::unique_ptr<Bus> connect(BusType type, tiny::Timers& timers,
                             tiny::FdWatch& watches, std::string* error);

} // namespace tiny::dbus
