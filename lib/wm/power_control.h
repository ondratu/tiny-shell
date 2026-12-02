#pragma once

#include <functional>
#include <optional>
#include <string>

#include "wm/power.h"

namespace tiny::wm {

/**
 * @short What restarts, shuts down and suspends the computer for the shell and
 * tells it of a sleep, besides the commands of `[commands]`.
 *
 * It is logind (`Logind`). The manager knows only this, so a build without
 * D-Bus links none of it.
 */
class PowerControl {
  public:
    PowerControl() = default;
    virtual ~PowerControl() = default;

    PowerControl(const PowerControl&) = delete;
    PowerControl& operator=(const PowerControl&) = delete;

    //! Whether it can do the action for this user (maybe after it asked for a
    //! password); empty while it is not known
    virtual std::optional<bool> offers(PowerAction action) const = 0;

    //! Ask again what it offers, which may have changed meanwhile; `offers()`
    //! keeps what it knows until the answers come
    virtual void refresh() = 0;

    //! Ask for the action; `failed` gets the reason when it is refused
    virtual void
    perform(PowerAction action,
            const std::function<void(const std::string&)>& failed) = 0;

    //! Whether a sleep of the computer has to wait for the shell
    virtual void delay_sleep(bool wanted) = 0;

    //! The screen is ready, the computer may sleep
    virtual void sleep_ready() = 0;

    //! Whether the screen of the session is locked
    virtual void set_locked_hint(bool locked) = 0;

    std::function<void()> on_changed; //!< `offers()` changed
    //! The computer goes to sleep (true) or woke up (false)
    std::function<void(bool)> on_sleep;
    std::function<void()> on_lock; //!< lock the screen of the session
};

} // namespace tiny::wm
