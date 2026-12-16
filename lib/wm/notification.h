#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "image/image.h"

namespace tiny::wm {

//! The urgency of the specification (the hint `urgency`)
enum class Urgency : uint8_t { Low = 0, Normal = 1, Critical = 2 };

//! Why a notification was closed, the numbers of `NotificationClosed`
enum class CloseReason : uint32_t {
    Expired = 1,
    Dismissed = 2, //!< by the user
    Closed = 3,    //!< by the program, `CloseNotification`
    Undefined = 4
};

//! The sizes that a program can't go over; what is longer is cut
namespace notification_limit {
constexpr size_t app_name = 64;
constexpr size_t summary = 160;
constexpr size_t body = 1024;
constexpr size_t icon = 256;
constexpr size_t desktop_entry = 64;
constexpr size_t action_key = 64;
constexpr size_t action_label = 64;
constexpr size_t actions = 4; //!< pairs of a key and a label
//! The longest side of a picture of a program (`image-data`); a bigger one is
//! no picture
constexpr int image_side = 128;
//! The longest time a notification stays on the screen
constexpr std::chrono::milliseconds longest{std::chrono::minutes(10)};
} // namespace notification_limit

//! A button of a notification
struct NotificationAction {
    std::string key;
    std::string label;
};

//! What a program asked to show; every text is already safe to draw
struct Notification {
    uint32_t id = 0;
    std::string sender; //!< the unique name on the bus
    std::string app_name;
    //! The name of a theme icon (a path is not used), may be empty
    std::string icon;
    //! The picture of the program (the hint `image-data`), empty without one
    image::Image image;
    //! The desktop file of the program (the hint `desktop-entry`) without
    //! `.desktop`, may be empty
    std::string desktop_entry;
    std::string summary;
    std::string body; //!< plain text
    std::vector<NotificationAction> actions;
    Urgency urgency = Urgency::Normal;
    //! How long the popup stays, 0 for as long as the user does not close it
    std::chrono::milliseconds timeout{0};
    //! Not kept in the list of the notifications after the popup is gone
    bool transient = false;
    //! When it came; the epoch (the default) when that is not known
    std::chrono::system_clock::time_point received;

    //! The names the program is known by: the desktop file, then its name
    std::vector<std::string> application_names() const;

    //! Whether a window (its desktop file id and `WM_CLASS`) is of the program
    bool is_of_application(std::string_view app_id, std::string_view wm_class,
                           std::string_view wm_instance) const;
};

//! The id of a desktop file without `.desktop`
std::string_view without_desktop_suffix(std::string_view name);

/**
 * @short Whether a window belongs to the application of a name.
 *
 * The name is an id of a desktop file (with or without `.desktop`), or what
 * the program calls itself; the window is known by the id of its desktop file
 * and by `WM_CLASS`. The case does not matter. An empty name is nobody.
 */
bool of_application(std::string_view name, std::string_view app_id,
                    std::string_view wm_class, std::string_view wm_instance);

/**
 * @short A text of a program made safe to draw.
 *
 * Markup of the specification (`<b> <i> <u> <a> <img>`) is dropped with its
 * entities decoded, the control characters (but a new line) and the bytes that
 * are no UTF-8 are removed, and what is over `limit` bytes is cut between two
 * characters. `single_line` makes a new line a space.
 */
std::string clean_text(std::string_view text, size_t limit, bool markup = false,
                       bool single_line = false);

/**
 * @short How long ago a notification came: "now" (under a minute), "5 min
 * ago", "3 h ago", "2 d ago", rounded down. Empty when `received` is not known
 * (the epoch).
 */
std::string
notification_age_text(std::chrono::system_clock::time_point received,
                      std::chrono::system_clock::time_point now);

//! The time of a notification, from the `expire_timeout` of `Notify` (in
//! milliseconds) and the urgency: -1 is the choice of the server, 0 never
std::chrono::milliseconds notification_timeout(int64_t asked, Urgency urgency);

} // namespace tiny::wm
