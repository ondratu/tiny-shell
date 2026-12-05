#pragma once

#include <functional>
#include <memory>
#include <string>

#include "dbus/bus.h"
#include "demo/registry.h"

namespace tiny::demo {

/**
 * @short The session bus of the program, connected when a command needs it
 * first.
 */
class SessionBus {
  public:
    //! Makes the connection; null with the reason in `error`
    using Connect =
            std::function<std::unique_ptr<tiny::dbus::Bus>(std::string& error)>;

    explicit SessionBus(Connect connect_arg): connect(std::move(connect_arg)) {}

    SessionBus(const SessionBus&) = delete;
    SessionBus& operator=(const SessionBus&) = delete;

    //! The bus; null with the reason in `why` when there is none (any more)
    tiny::dbus::Bus* get(std::string& why);

  private:
    Connect connect;
    std::unique_ptr<tiny::dbus::Bus> bus;
    std::string failure;
    bool tried = false;
};

//! The result for a call of `service` that was answered with an error:
//! `unsupported` when nobody offers the service, else `fail`
Result call_failed(const tiny::dbus::Message& reply,
                   const std::string& service);

} // namespace tiny::demo
