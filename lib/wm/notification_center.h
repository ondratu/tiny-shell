#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "wm/notification_store.h"

namespace tiny::wm {

/**
 * @short The notifications of programs, as the manager sees them: the store
 * to show and the answer of the user.
 *
 * It is `NotificationService`, `org.freedesktop.Notifications` of the session
 * bus. The manager knows only this, so a build without D-Bus links none of it.
 */
class NotificationCenter {
  public:
    NotificationCenter() = default;
    virtual ~NotificationCenter() = default;

    NotificationCenter(const NotificationCenter&) = delete;
    NotificationCenter& operator=(const NotificationCenter&) = delete;

    //! The key of the click on the popup itself, in the specification
    static constexpr const char* default_action = "default";

    virtual NotificationStore& store() = 0;

    //! What is shown changed (a notification came, went or its popup ended);
    //! not called from the destructor
    std::function<void()> on_changed;

    /**
     * @short The user pressed the button `key` of a notification (a popup or
     * one of the list); false when it is not there.
     *
     * The `token` (not empty) is the startup id the program may use to show
     * its window; it is sent before the key.
     */
    virtual bool invoke(uint32_t id, const std::string& key,
                        const std::string& token) = 0;
};

} // namespace tiny::wm
