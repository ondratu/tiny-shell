#include "wm/notification_store.h"

#include <algorithm>
#include <utility>

namespace tiny::wm {

uint32_t NotificationStore::make_id()
{
    // 0 is no notification; a number that is still used is skipped
    for (;;) {
        const uint32_t id = next_id++;
        if (next_id == 0) {
            next_id = 1;
        }
        if (id != 0 && find(id) == nullptr) {
            return id;
        }
    }
}

std::vector<NotificationStore::Entry>::iterator
NotificationStore::locate(uint32_t id)
{
    return std::find_if(list.begin(), list.end(), [id](const Entry& entry) {
        return entry.notification.id == id;
    });
}

const NotificationStore::Entry* NotificationStore::find(uint32_t id) const
{
    const auto it =
            std::find_if(list.begin(), list.end(), [id](const Entry& entry) {
                return entry.notification.id == id;
            });
    return it == list.end() ? nullptr : &*it;
}

void NotificationStore::changed() const
{
    if (on_changed) {
        on_changed();
    }
}

void NotificationStore::remove(std::vector<Entry>::iterator at,
                               CloseReason reason)
{
    const Notification gone = std::move(at->notification);
    list.erase(at);
    if (on_closed) {
        on_closed(gone, reason);
    }
}

uint32_t NotificationStore::add(Notification note, uint32_t replaces,
                                Clock::time_point now)
{
    bool replaced = false;
    uint32_t id = 0;
    const auto old = replaces == 0 ? list.end() : locate(replaces);
    if (old != list.end() && old->notification.sender == note.sender) {
        id = replaces;
        list.erase(old); // the new one is the newest, and no one is told
        replaced = true;
    }
    if (!replaced) {
        id = make_id();
        auto own = static_cast<size_t>(std::count_if(
                list.begin(), list.end(), [&](const Entry& entry) {
                    return entry.notification.sender == note.sender;
                }));
        while (own >= max_per_sender) {
            const auto oldest = std::find_if(
                    list.begin(), list.end(), [&](const Entry& entry) {
                        return entry.notification.sender == note.sender;
                    });
            remove(oldest, CloseReason::Undefined);
            --own;
        }
        while (list.size() >= max_total) {
            remove(list.begin(), CloseReason::Undefined);
        }
    }
    note.id = id;
    Entry entry;
    entry.expires = note.timeout.count() > 0 ? now + note.timeout
                                             : Clock::time_point::max();
    entry.popup = !is_quiet || note.urgency == Urgency::Critical;
    entry.notification = std::move(note);
    list.push_back(std::move(entry));
    changed();
    return id;
}

bool NotificationStore::close(uint32_t id, CloseReason reason)
{
    const auto it = locate(id);
    if (it == list.end()) {
        return false;
    }
    remove(it, reason);
    changed();
    return true;
}

bool NotificationStore::close(uint32_t id, CloseReason reason,
                              const std::string& sender)
{
    const auto it = locate(id);
    if (it == list.end() || it->notification.sender != sender) {
        return false;
    }
    remove(it, reason);
    changed();
    return true;
}

void NotificationStore::set_quiet(bool value)
{
    if (value == is_quiet) {
        return;
    }
    is_quiet = value;
    bool ended = false;
    for (Entry& entry : list) {
        if (is_quiet && entry.popup &&
            entry.notification.urgency != Urgency::Critical) {
            entry.popup = false;
            entry.expires = Clock::time_point::max();
            ended = true;
        }
    }
    if (ended) {
        changed();
    }
}

void NotificationStore::clear(CloseReason reason)
{
    if (list.empty()) {
        return;
    }
    std::vector<Entry> all;
    all.swap(list);
    for (const Entry& entry : all) {
        if (on_closed) {
            on_closed(entry.notification, reason);
        }
    }
    changed();
}

void NotificationStore::expire(Clock::time_point now)
{
    std::vector<uint32_t> due;
    for (const Entry& entry : list) {
        if (entry.popup && entry.expires <= now) {
            due.push_back(entry.notification.id);
        }
    }
    for (const uint32_t id : due) {
        const auto it = locate(id);
        if (it == list.end() || !it->popup) {
            continue; // a function that was called has changed the list
        }
        if (it->notification.transient) {
            remove(it, CloseReason::Expired);
        } else {
            // the program is not told: for it the notification is still
            // open, and the user may come to it later
            it->popup = false;
            it->expires = Clock::time_point::max();
        }
    }
    if (!due.empty()) {
        changed();
    }
}

std::optional<NotificationStore::Clock::time_point>
NotificationStore::next_expiry() const
{
    std::optional<Clock::time_point> next;
    for (const Entry& entry : list) {
        if (entry.popup && entry.expires != Clock::time_point::max() &&
            (!next || entry.expires < *next)) {
            next = entry.expires;
        }
    }
    return next;
}

} // namespace tiny::wm
