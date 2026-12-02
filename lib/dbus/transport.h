#pragma once

#include <cstdint>
#include <functional>

#include "dbus/message.h"

namespace tiny::dbus {

/**
 * @short The connection under a `Bus`: it moves messages and nothing else.
 *
 * The one of libdbus is in `libdbus.cc`; the tests have a bus of their own, so
 * what is above needs no daemon.
 */
class Transport {
  public:
    Transport() = default;
    virtual ~Transport() = default;

    Transport(const Transport&) = delete;
    Transport& operator=(const Transport&) = delete;

    /**
     * @short Queue the message to be sent.
     *
     * Returns its serial; 0 when it can't be sent (the connection is closed,
     * or a name or a text of it is not valid). Nothing is received and no
     * function is called from inside.
     */
    virtual uint32_t send(const Message& message) = 0;

    //! A message came; called from the event loop. Set by the owner.
    std::function<void(const Message&)> on_message;

    //! The connection is gone; called from the event loop, once
    std::function<void()> on_closed;
};

} // namespace tiny::dbus
