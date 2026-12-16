#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "dbus/bus.h"
#include "timers.h"
#include "wm/notification_center.h"
#include "wm/notification_store.h"

namespace tiny::wm {

/**
 * @short `org.freedesktop.Notifications` on the session bus: the part of the
 * Desktop Notifications Specification that programs (and `notify-send`) use.
 *
 * `Notify`, `CloseNotification`, `GetCapabilities` and `GetServerInformation`,
 * and the signals `NotificationClosed`, `ActivationToken` and `ActionInvoked`,
 * which go only to the program of the notification. What a program sends is
 * cut to sizes of `notification_limit` and drawn as plain text (the markup of a body is
 * dropped), so the service takes what a careless program sends and what a
 * hostile one does without harm. Images (`image-data`, sounds, and the other
 * hints that are not known) are ignored; what it can't do is not in
 * `GetCapabilities`.
 *
 * The notifications are in `store()`, which the display reads and changes
 * (dismiss), and `invoke()` is the button of a notification. Without the name
 * (another notification daemon runs) a message says so and nothing is shown.
 */
class NotificationService : public NotificationCenter {
  public:
    //! `timers` and `bus` must live longer; `version` is what
    //! `GetServerInformation` says. Takes the name on `bus`.
    NotificationService(std::shared_ptr<tiny::dbus::Bus> bus,
                        tiny::Timers& timers, std::string version);

    //! Gives the name back
    ~NotificationService() override;

    NotificationStore& store() override { return notifications; }

    /**
     * @short The user pressed the button `key` of a notification, also of one
     * whose popup is gone.
     *
     * The program gets `ActivationToken` (when there is a `token`), then
     * `ActionInvoked`, and the notification is closed. False when the
     * notification (or the key) is not there.
     */
    bool invoke(uint32_t id, const std::string& key,
                const std::string& token) override;

    //! The time of the popups; the tests move it
    std::function<NotificationStore::Clock::time_point()> now = [] {
        return NotificationStore::Clock::now();
    };

  private:
    tiny::dbus::Message on_call(const tiny::dbus::Message& call);
    tiny::dbus::Message notify(const tiny::dbus::Message& call);
    tiny::dbus::Message close_notification(const tiny::dbus::Message& call);
    //! A signal to one program
    void tell(const std::string& sender, const char* member,
              std::vector<tiny::dbus::Value> args);
    //! Wake up when the next popup ends
    void schedule();

    std::shared_ptr<tiny::dbus::Bus> bus;
    tiny::Timers& timers;
    tiny::dbus::Scope scope;
    std::string version;
    NotificationStore notifications;
    tiny::Timers::Id timer = 0;
};

} // namespace tiny::wm
