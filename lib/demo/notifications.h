#pragma once

#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <vector>

#include "demo/registry.h"
#include "demo/session_bus.h"
#include "timers.h"

namespace tiny::demo {

/**
 * @short The client side of the Desktop Notifications Specification 1.2:
 * `notify send`, `notify close` and `notify caps`.
 *
 * The signals of the notifications that were sent by this program become the
 * events `notification.closed`, `notification.action` and
 * `notification.token`. What a server that is gone gave is forgotten: another
 * one gives the same ids to others.
 */
class Notifications {
  public:
    //! The bus and the timers must live longer
    Notifications(SessionBus& bus, tiny::Timers& timers, Emit emit);

    void add_commands(Registry& registry);

    //! How long `notify close` waits for the signal
    static constexpr std::chrono::seconds closing{3};

  private:
    //! A `notify close` that waits for the reply and the signal
    struct Closing {
        Done done;
        bool replied = false;
        bool borrowed = false; //!< the id is not one of an own notification
        tiny::Timers::Id timer = 0;
    };

    //! The bus with the signals subscribed; null when `done` got the reason
    tiny::dbus::Bus* attach(const Done& done);
    void send(const Args& args, const Done& done);
    void close(const Args& args, const Done& done);
    void capabilities(const Done& done);
    void on_signal(const tiny::dbus::Message& signal);
    //! A `Notify` is answered with `id`: tell what came before the answer
    void answered(uint32_t id);
    void on_owner(const std::string& now);
    void finish_close(uint32_t id);
    void end_close(uint32_t id, const Result& result);

    SessionBus& session;
    tiny::Timers& timers;
    Emit emit;
    std::unique_ptr<tiny::dbus::Scope> calls;
    std::set<uint32_t> sent;             //!< the ids that are open
    std::map<uint32_t, uint32_t> closed; //!< the id and the reason
    std::map<uint32_t, Closing> closings;
    //! Signals of unknown ids that came while a `Notify` waits
    std::vector<tiny::dbus::Message> early;
    int sending = 0;   //!< the calls of `Notify` that wait
    uint32_t last = 0; //!< the id of the last `notify send`
    std::string owner; //!< of the service
};

} // namespace tiny::demo
