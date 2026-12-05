#pragma once

#include <chrono>
#include <cstdint>
#include <memory>

#include "demo/registry.h"
#include "demo/session_bus.h"
#include "timers.h"

namespace tiny::demo {

/**
 * @short The client side of the Idle Inhibition Service
 * (`org.freedesktop.ScreenSaver`): `inhibit on`, `off` and `state`.
 *
 * Where the session manager of GNOME runs, it is asked whether the idle time
 * is inhibited, before the call and after it. Elsewhere, and when something
 * inhibited it before, a person has to see that the screen stays on. The
 * inhibition ends with the program. The event `inhibit.lost` tells that the
 * service that held it is gone.
 */
class Inhibit {
  public:
    //! The bus and the timers must live longer
    Inhibit(SessionBus& bus, tiny::Timers& timers, Emit emit);

    void add_commands(Registry& registry);

    bool active() const { return held; }

    //! How often the session manager is asked again, and how long it waits
    static constexpr int attempts = 10;
    static constexpr std::chrono::milliseconds pause{200};

  private:
    tiny::dbus::Bus* attach(const Done& done);
    void on(const Args& args, const Done& done);
    void off(const Done& done);
    //! Ask the session manager of GNOME whether idleness is inhibited, by
    //! whoever; false when the question can't be sent
    bool ask_manager(const tiny::dbus::Bus::Reply& reply);
    void take(const std::string& reason, bool others, const Done& done);
    //! Whether the session manager sees it now, asked `left` times; `others`
    //! when something inhibited before this program did
    void confirm(int left, bool others, const Done& done);
    //! End the command when the inhibition is gone already; true then
    bool lost(const Done& done);
    void on_owner(const std::string& now);

    SessionBus& session;
    tiny::Timers& timers;
    Emit emit;
    std::unique_ptr<tiny::dbus::Scope> calls;
    uint32_t cookie = 0;
    bool held = false; //!< a cookie may be 0
    bool busy = false; //!< a command waits
    std::string owner; //!< of the service
};

} // namespace tiny::demo
