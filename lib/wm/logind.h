#pragma once

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "dbus/bus.h"
#include "wm/power.h"

namespace tiny::wm {

/**
 * @short logind (`org.freedesktop.login1`, of systemd or elogind) on the
 * system bus.
 *
 * It carries out Restart, Shutdown, Suspend and Hibernate, it tells that the
 * computer is going to sleep and waits for the screen lock (a delay lock), and
 * it asks the session to lock (`loginctl lock-session`). Without logind on the
 * bus nothing happens: `offers()` knows nothing and no function is called.
 *
 * Its signals are believed only from the owner of the name (see `Bus`). The
 * signal `Unlock` is not followed: only the password unlocks the screen.
 */
class Logind {
  public:
    //! `bus` must live longer. `session_id` is `XDG_SESSION_ID` ("" when
    //! unknown), `pid` the one of the shell, which finds the session without it.
    Logind(tiny::dbus::Bus& bus, std::string session_id, int pid);

    Logind(const Logind&) = delete;
    Logind& operator=(const Logind&) = delete;

    //! Whether logind can do the action for this user (maybe after it asked
    //! for a password); empty while it is not known, also without logind
    std::optional<bool> offers(PowerAction action) const;

    //! Ask for the action; `failed` gets the reason when logind refuses
    void perform(PowerAction action,
                 const std::function<void(const std::string&)>& failed);

    /**
     * @short Whether a sleep of the computer has to wait for the shell.
     *
     * While wanted, a delay lock of logind is held; it is taken again after
     * every sleep.
     */
    void delay_sleep(bool wanted);

    //! Whether the delay lock is held at the moment
    bool delays_sleep() const { return inhibitor != nullptr; }

    //! The screen is ready: give the delay lock back, the computer may sleep
    void sleep_ready() { inhibitor.reset(); }

    //! Tell logind whether the screen of the session is locked
    void set_locked_hint(bool locked);

    //! The object path of the session, "" while it is not known
    const std::string& get_session() const { return session; }

    std::function<void()> on_changed; //!< `offers()` changed
    //! The computer goes to sleep (true) or woke up (false)
    std::function<void(bool)> on_sleep;
    std::function<void()> on_lock; //!< lock the screen of the session

  private:
    static constexpr size_t actions = 4;

    void on_owner(const std::string& now);
    void ask(PowerAction action);
    void find_session(bool by_id);
    void follow_session(const std::string& path);
    void take_delay();
    void send_locked_hint();

    tiny::dbus::Bus& bus;
    tiny::dbus::Scope always;  //!< the name of logind and `PrepareForSleep`
    tiny::dbus::Scope service; //!< what belongs to the logind that runs now
    std::string session_id;
    int pid;
    std::string owner; //!< of the name, "" without logind
    std::string session;
    std::array<std::optional<bool>, actions> offered;
    bool delay_wanted = false;
    bool delay_asked = false; //!< `Inhibit` waits for its answer
    bool going_to_sleep = false;
    bool told_delay_problem = false;
    std::shared_ptr<const tiny::dbus::Descriptor> inhibitor;
    std::optional<bool> locked_hint;
};

} // namespace tiny::wm
