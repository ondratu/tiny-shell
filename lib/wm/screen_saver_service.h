#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>

#include "dbus/bus.h"
#include "wm/idle_inhibitor.h"

namespace tiny::wm {

/**
 * @short `org.freedesktop.ScreenSaver` on the session bus, the part of the
 * Idle Inhibition Service specification that video players and browsers use:
 * `Inhibit` and `UnInhibit`.
 *
 * An inhibition ends with `UnInhibit` of the program that asked for it, or
 * when that program leaves the bus. The object is also at `/ScreenSaver`,
 * where older programs look for it. Without the name (another screen saver
 * service runs) a message says so and nothing is inhibited.
 */
class ScreenSaverService : public IdleInhibitor {
  public:
    //! Inhibitions beyond these numbers are refused, so a program can't fill
    //! the memory
    static constexpr size_t max_inhibitions = 256;
    static constexpr size_t max_per_program = 32;

    //! Take the name on `bus`
    explicit ScreenSaverService(std::shared_ptr<tiny::dbus::Bus> bus);

    //! Gives the name back
    ~ScreenSaverService() override;

    bool inhibited() const override { return !cookies.empty(); }

    //! The inhibitions that are held
    size_t size() const { return cookies.size(); }

  private:
    struct Program {
        tiny::dbus::Bus::Id watch = 0; //!< of its name on the bus
        size_t count = 0;              //!< its inhibitions
    };

    tiny::dbus::Message on_call(const tiny::dbus::Message& call);
    tiny::dbus::Message inhibit(const tiny::dbus::Message& call);
    tiny::dbus::Message uninhibit(const tiny::dbus::Message& call);
    //! Forget everything of a program that left the bus
    void drop(const std::string& sender);
    void changed();

    std::shared_ptr<tiny::dbus::Bus> bus;
    tiny::dbus::Scope scope;
    std::map<uint32_t, std::string> cookies; //!< the sender of each
    std::map<std::string, Program> programs; //!< by the unique name
    uint32_t last_cookie = 0;
};

} // namespace tiny::wm
