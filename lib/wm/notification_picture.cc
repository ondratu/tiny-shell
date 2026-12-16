#include "wm/notification_picture.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <system_error>

namespace tiny::wm {

namespace {

//! A file that can be read at once: a pipe or a device would stop the loop
bool is_file(const std::string& path)
{
    std::error_code error;
    return std::filesystem::is_regular_file(path, error);
}

//! The icon of a name in the theme; a path is taken only when it comes from
//! a desktop file (`trusted`), not from the program that sends the text
std::optional<image::Image> themed(const xdg::IconTheme& theme,
                                   const std::string& name, int side,
                                   bool trusted)
{
    if (name.empty() || (!trusted && name.find('/') != std::string::npos)) {
        return std::nullopt;
    }
    const std::string file = theme.find(name, side);
    if (file.empty() || !is_file(file)) {
        return std::nullopt;
    }
    const auto loaded = image::load_image(file, side);
    return loaded ? image::scale_image(*loaded, side) : std::nullopt;
}

std::string lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return text;
}

//! The icon of the desktop file of the program
std::string application_icon_name(const Notification& note,
                                  const ApplicationIcon& icon_of)
{
    for (const std::string& name : note.application_names()) {
        for (const std::string& id : {name, lower(name)}) {
            const std::string icon = icon_of(id + ".desktop");
            if (!icon.empty()) {
                return icon;
            }
        }
    }
    return {};
}

} // namespace

std::optional<image::Image>
notification_image_data(int width, int height, int rowstride, bool has_alpha,
                        int bits_per_sample, int channels,
                        const std::string& data)
{
    if (width < 1 || height < 1 || width > notification_limit::image_side ||
        height > notification_limit::image_side || bits_per_sample != 8 ||
        channels != (has_alpha ? 4 : 3)) {
        return std::nullopt;
    }
    const auto row = static_cast<size_t>(width) * static_cast<size_t>(channels);
    if (rowstride < 0 || static_cast<size_t>(rowstride) < row) {
        return std::nullopt;
    }
    const auto stride = static_cast<size_t>(rowstride);
    const auto rows = static_cast<size_t>(height);
    // the last row may miss its padding; divided, so nothing can overflow
    if (data.size() < row || rows - 1 > (data.size() - row) / stride) {
        return std::nullopt;
    }
    std::vector<unsigned char> rgba;
    rgba.reserve(static_cast<size_t>(width) * rows * 4);
    for (size_t y = 0; y < rows; ++y) {
        const auto* line = reinterpret_cast<const unsigned char*>(data.data()) +
                           y * stride;
        for (int x = 0; x < width; ++x) {
            const unsigned char* pixel =
                    line +
                    static_cast<size_t>(x) * static_cast<size_t>(channels);
            rgba.push_back(pixel[0]);
            rgba.push_back(pixel[1]);
            rgba.push_back(pixel[2]);
            rgba.push_back(has_alpha ? pixel[3] : 0xFF);
        }
    }
    return image::premultiplied(rgba.data(), width, height);
}

NotificationPictures notification_pictures(const Notification& note,
                                           const xdg::IconTheme& theme,
                                           const ApplicationIcon& icon_of,
                                           int image_side, int app_side)
{
    NotificationPictures rv;
    if (note.image.valid()) {
        rv.image = image::scale_image(note.image, image_side);
    }
    if (!rv.image) {
        rv.image = themed(theme, note.icon, image_side, false);
    }
    const std::string app_icon = application_icon_name(note, icon_of);
    if (rv.image) {
        // the same icon twice is no use
        if (app_icon != note.icon) {
            rv.app = themed(theme, app_icon, app_side, true);
        }
    } else {
        rv.image = themed(theme, app_icon, image_side, true);
    }
    return rv;
}

} // namespace tiny::wm
