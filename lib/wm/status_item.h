#pragma once

#include <string>

#include "dbus/value.h"
#include "image/image.h"

namespace tiny::wm {

//! What a program says about its icon (`org.kde.StatusNotifierItem`)
struct StatusItem {
    std::string service; //!< the bus name of the program
    std::string path;    //!< of the object of the item
    std::string id;
    std::string title;
    std::string status = "Active"; //!< "Passive", "Active", "NeedsAttention"
    std::string icon_name;
    std::string attention_icon_name;
    std::string icon_theme_path; //!< more icons of the program
    image::Image icon;           //!< `IconPixmap`, the one that fits best
    image::Image attention_icon; //!< `AttentionIconPixmap`
    std::string menu;            //!< the object of its menu, "" for none
    bool item_is_menu = false;   //!< a click opens the menu
    bool ready = false;          //!< the program has told its properties

    //! The name of the item on the bus, as the watcher lists it
    std::string key() const { return service + path; }

    //! A passive item asks not to be shown
    bool visible() const { return ready && status != "Passive"; }

    bool needs_attention() const { return status == "NeedsAttention"; }
};

/**
 * @short The picture of `IconPixmap` (`a(iiay)`: width, height, ARGB32 in
 * network byte order) that fits `size` pixels best.
 *
 * The smallest one that is not smaller than `size`, else the biggest. An
 * invalid image when there is none that is right: a side out of
 * 1..`image::MAX_SOURCE_SIZE` or data that is not width * height * 4 bytes.
 */
image::Image status_pixmap(const dbus::Value& pixmaps, int size);

//! Read the dictionary of the properties into the item (its service and path
//! stay); `icon_size` chooses the pixmaps. The item is ready then.
void read_status_item(const dbus::Value& properties, int icon_size,
                      StatusItem& item);

/**
 * @short What `RegisterStatusNotifierItem` names: a bus name (its object is
 * `/StatusNotifierItem`), or an object path of the caller (the libraries of
 * the app indicators do that).
 *
 * False when the name or the path is not valid.
 */
bool status_item_address(const std::string& argument, const std::string& sender,
                         std::string& service, std::string& path);

} // namespace tiny::wm
