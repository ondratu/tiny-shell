#include "wm/status_item.h"

#include <algorithm>
#include <vector>

#include "dbus/message.h"

namespace tiny::wm {

namespace {

//! The pictures of one property that are looked at
constexpr size_t max_pixmaps = 32;

struct Pixels {
    int width = 0;
    int height = 0;
    const std::string* data = nullptr;

    int side() const { return std::max(width, height); }
};

//! Whether `candidate` fits `size` better than `best`
bool better(const Pixels& candidate, const Pixels& best, int size)
{
    if (best.data == nullptr) {
        return true;
    }
    if (best.side() < size) {
        return candidate.side() > best.side();
    }
    return candidate.side() >= size && candidate.side() < best.side();
}

} // namespace

image::Image status_pixmap(const dbus::Value& pixmaps, int size)
{
    const std::vector<dbus::Value>& list = pixmaps.unwrapped().items();
    Pixels best;
    for (size_t i = 0; i < std::min(list.size(), max_pixmaps); ++i) {
        const long long width = list[i].at(0).as_int();
        const long long height = list[i].at(1).as_int();
        const std::string& data = list[i].at(2).as_bytes();
        if (width < 1 || height < 1 || width > image::MAX_SOURCE_SIZE ||
            height > image::MAX_SOURCE_SIZE ||
            data.size() != static_cast<size_t>(width * height) * 4) {
            continue;
        }
        const Pixels candidate{static_cast<int>(width),
                               static_cast<int>(height), &data};
        if (better(candidate, best, size)) {
            best = candidate;
        }
    }
    if (best.data == nullptr) {
        return {};
    }
    // A R G B to R G B A
    std::vector<unsigned char> rgba(best.data->begin(), best.data->end());
    for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
        std::rotate(rgba.begin() + static_cast<std::ptrdiff_t>(i),
                    rgba.begin() + static_cast<std::ptrdiff_t>(i) + 1,
                    rgba.begin() + static_cast<std::ptrdiff_t>(i) + 4);
    }
    return image::premultiplied(rgba.data(), best.width, best.height);
}

void read_status_item(const dbus::Value& properties, int icon_size,
                      StatusItem& item)
{
    const auto text = [&properties](const char* key) {
        return properties.lookup(key).as_string();
    };
    item.id = text("Id");
    item.title = text("Title");
    const std::string status = text("Status");
    item.status = status.empty() ? "Active" : status;
    item.icon_name = text("IconName");
    item.attention_icon_name = text("AttentionIconName");
    item.icon_theme_path = text("IconThemePath");
    item.icon = status_pixmap(properties.lookup("IconPixmap"), icon_size);
    item.attention_icon =
            status_pixmap(properties.lookup("AttentionIconPixmap"), icon_size);
    const std::string menu = text("Menu");
    // "/NO_DBUSMENU" and "/" are how some programs say they have none
    item.menu = menu == "/" || menu == "/NO_DBUSMENU" ||
                                !dbus::valid_object_path(menu)
                        ? std::string()
                        : menu;
    item.item_is_menu = properties.lookup("ItemIsMenu").as_bool();
    item.ready = true;
}

bool status_item_address(const std::string& argument, const std::string& sender,
                         std::string& service, std::string& path)
{
    if (!argument.empty() && argument.front() == '/') {
        service = sender;
        path = argument;
    } else {
        service = argument;
        path = "/StatusNotifierItem";
    }
    return dbus::valid_bus_name(service) && dbus::valid_object_path(path);
}

} // namespace tiny::wm
