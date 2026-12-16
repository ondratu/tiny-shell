#pragma once

#include <functional>
#include <optional>
#include <string>

#include "image/image.h"
#include "wm/notification.h"
#include "xdg/icon_theme.h"

namespace tiny::wm {

/**
 * @short The picture of the hint `image-data` of a notification.
 *
 * The arguments are the members of the structure `(iiibiiay)` of the
 * specification. The picture is nothing unless it is 8 bits per channel with
 * 3 channels (4 with `has_alpha`), no side is over
 * `notification_limit::image_side` and the rows and the data fit one another
 * (the last row may miss its padding). It is premultiplied.
 */
std::optional<image::Image>
notification_image_data(int width, int height, int rowstride, bool has_alpha,
                        int bits_per_sample, int channels,
                        const std::string& data);

//! The pictures of the card of a notification
struct NotificationPictures {
    //! The big one: the picture of the program, the icon it names, or the
    //! icon of the program
    std::optional<image::Image> image;
    //! The small one of the program; nothing when `image` is that already
    std::optional<image::Image> app;
};

//! The name of the icon of an application by the id of its desktop file
//! (with `.desktop`), empty when the application is not known
using ApplicationIcon = std::function<std::string(const std::string& id)>;

/**
 * @short The pictures of a notification, `image_side` and `app_side` pixels
 * on the longer side.
 *
 * The icon that a program names is used only as a name in `theme`: a path
 * would let it show any file. The icon of the program is the one of its
 * desktop file (`desktop-entry`, or what it calls itself).
 */
NotificationPictures notification_pictures(const Notification& note,
                                           const xdg::IconTheme& theme,
                                           const ApplicationIcon& icon_of,
                                           int image_side, int app_side);

} // namespace tiny::wm
