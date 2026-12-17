#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "wm/notification.h"

namespace tiny::wm {

/**
 * @short The notifications that are shown or wait in the list, with their
 * numbers and times; no D-Bus, no X.
 *
 * A notification is a popup until its time runs out, then it stays in the list
 * (what the count of the panel is) until the user dismisses it, or the program
 * takes it back; the user may come to it after hours. A transient one goes
 * with its popup. The program is told (`on_closed`) when the notification
 * goes, never when only the popup ends (except of a transient one).
 *
 * The numbers of the sizes keep a program that sends too many from filling
 * the memory or pushing everything else out: a program has at most
 * `max_per_sender` notifications (its oldest one goes), the list `max_total`.
 *
 * The functions are called after the state is consistent, and may read the
 * store but not change it.
 */
class NotificationStore {
  public:
    using Clock = std::chrono::steady_clock;

    static constexpr size_t max_total = 50;
    static constexpr size_t max_per_sender = 20;

    struct Entry {
        Notification notification;
        bool popup = true; //!< still shown as a popup
        //! When the popup goes; `Clock::time_point::max()` for never
        Clock::time_point expires = Clock::time_point::max();
    };

    //! The numbers start at `first_id` (for the test of the wrap around)
    explicit NotificationStore(uint32_t first_id = 1): next_id(first_id) {}

    /**
     * @short Add `note` (its `id` is ignored) as a new popup; the number of it.
     *
     * With `replaces` of a notification of the same sender, that one is
     * replaced and keeps its number, and its popup comes again; any other
     * `replaces` is a new notification.
     */
    uint32_t add(Notification note, uint32_t replaces = 0,
                 Clock::time_point now = Clock::now());

    /**
     * @short Take a notification away; false when there is none such.
     *
     * With `sender`, only the notification of that program goes (the others
     * are not touched by a program).
     */
    bool close(uint32_t id, CloseReason reason);
    bool close(uint32_t id, CloseReason reason, const std::string& sender);

    /**
     * @short Do not disturb: the new notifications are not popups (they wait
     * in the list), but the critical ones; the popups that are shown go.
     *
     * A transient notification is kept in the list as well, there is no popup
     * for it to go with.
     */
    void set_quiet(bool value);
    bool quiet() const { return is_quiet; }

    //! Take all away (the user dismisses the list)
    void clear(CloseReason reason = CloseReason::Dismissed);

    //! End the popups whose time is up
    void expire(Clock::time_point now = Clock::now());

    //! When the next popup ends, none when no popup has a time
    std::optional<Clock::time_point> next_expiry() const;

    //! The oldest first
    const std::vector<Entry>& entries() const { return list; }
    const Entry* find(uint32_t id) const;
    size_t count() const { return list.size(); }

    //! A notification went (the reason is why); it is not in the list now
    std::function<void(const Notification&, CloseReason)> on_closed;

    //! What is in the list or in the popups changed
    std::function<void()> on_changed;

  private:
    std::vector<Entry>::iterator locate(uint32_t id);
    //! Remove the entry at `at` and tell the program
    void remove(std::vector<Entry>::iterator at, CloseReason reason);
    uint32_t make_id();
    void changed() const;

    std::vector<Entry> list;
    uint32_t next_id;
    bool is_quiet = false;
};

} // namespace tiny::wm
