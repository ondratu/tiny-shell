#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "fake_item.h"
#include "wm/status_item.h"

using fake_item::pixmap;
using fake_item::pixmaps;
using tiny::dbus::Value;
using tiny::wm::read_status_item;
using tiny::wm::status_item_address;
using tiny::wm::status_pixmap;
using tiny::wm::StatusItem;

TEST(StatusItemTest, the_pixels_come_in_network_byte_order)
{
    const auto picture = status_pixmap(pixmaps({pixmap(1, 1, 0xff102030)}), 16);
    ASSERT_TRUE(picture.valid());
    EXPECT_EQ(picture.at(0, 0), 0xff102030u);
    // premultiplied, as the pictures of the shell
    EXPECT_EQ(status_pixmap(pixmaps({pixmap(1, 1, 0x00ffffff)}), 16).at(0, 0),
              0u);
}

TEST(StatusItemTest, the_pixmap_that_fits_is_taken)
{
    const Value list =
            pixmaps({pixmap(8, 8, 0xff000000), pixmap(64, 64, 0xff000000),
                     pixmap(32, 32, 0xff000000), pixmap(16, 16, 0xff000000)});
    EXPECT_EQ(status_pixmap(list, 18).width, 32);
    EXPECT_EQ(status_pixmap(list, 16).width, 16);
    EXPECT_EQ(status_pixmap(list, 100).width, 64);
    EXPECT_EQ(status_pixmap(Value::variant(list), 4).width, 8);
}

TEST(StatusItemTest, a_pixmap_that_is_wrong_is_not_read)
{
    const Value short_data = Value::structure(
            {Value::int32(4), Value::int32(4), Value::bytes("abc")});
    EXPECT_FALSE(status_pixmap(pixmaps({short_data}), 16).valid());
    for (const auto& [width, height] :
         {std::pair<int, int>{0, 1}, {1, 0}, {5000, 1}, {1, 5000}, {-1, -4}}) {
        const Value bad =
                Value::structure({Value::int32(width), Value::int32(height),
                                  Value::bytes("abcd")});
        EXPECT_FALSE(status_pixmap(pixmaps({bad}), 16).valid());
    }
    EXPECT_FALSE(status_pixmap(Value::string("x"), 16).valid());
    EXPECT_FALSE(status_pixmap(Value(), 16).valid());
}

TEST(StatusItemTest, the_properties_are_read)
{
    StatusItem item;
    item.service = ":1.2";
    item.path = "/item";
    read_status_item(
            Value::dictionary(
                    {{"Id", Value::string("player")},
                     {"Title", Value::string("Player")},
                     {"Status", Value::string("NeedsAttention")},
                     {"IconName", Value::string("media-playback-start")},
                     {"AttentionIconName", Value::string("dialog-warning")},
                     {"IconThemePath", Value::string("/opt/icons")},
                     {"IconPixmap", pixmaps({pixmap(2, 2, 0xff000000)})},
                     {"AttentionIconPixmap",
                      pixmaps({pixmap(3, 3, 0xff000000)})},
                     {"Menu", Value::object_path("/menu")},
                     {"ItemIsMenu", Value::boolean(true)}}),
            16, item);
    EXPECT_TRUE(item.ready);
    EXPECT_EQ(item.key(), ":1.2/item");
    EXPECT_EQ(item.id, "player");
    EXPECT_EQ(item.title, "Player");
    EXPECT_TRUE(item.needs_attention());
    EXPECT_TRUE(item.visible());
    EXPECT_EQ(item.icon_name, "media-playback-start");
    EXPECT_EQ(item.attention_icon_name, "dialog-warning");
    EXPECT_EQ(item.icon_theme_path, "/opt/icons");
    EXPECT_EQ(item.icon.width, 2);
    EXPECT_EQ(item.attention_icon.width, 3);
    EXPECT_EQ(item.menu, "/menu");
    EXPECT_TRUE(item.item_is_menu);
}

TEST(StatusItemTest, an_item_without_properties_is_active_and_has_no_menu)
{
    StatusItem item;
    EXPECT_FALSE(item.visible()); // nothing is known of it
    for (const char* none : {"/", "/NO_DBUSMENU", "nonsense", ""}) {
        read_status_item(Value::dictionary({{"Menu", Value::string(none)}}), 16,
                         item);
        EXPECT_EQ(item.menu, "") << none;
    }
    EXPECT_EQ(item.status, "Active");
    EXPECT_TRUE(item.visible());
    read_status_item(Value::dictionary({{"Status", Value::string("Passive")}}),
                     16, item);
    EXPECT_FALSE(item.visible());
}

TEST(StatusItemTest, an_item_is_registered_by_its_name_or_its_path)
{
    std::string service;
    std::string path;
    EXPECT_TRUE(status_item_address("org.kde.StatusNotifierItem-1-1", ":1.9",
                                    service, path));
    EXPECT_EQ(service, "org.kde.StatusNotifierItem-1-1");
    EXPECT_EQ(path, "/StatusNotifierItem");
    EXPECT_TRUE(
            status_item_address("/org/ayatana/Item", ":1.9", service, path));
    EXPECT_EQ(service, ":1.9");
    EXPECT_EQ(path, "/org/ayatana/Item");
    EXPECT_FALSE(status_item_address("", ":1.9", service, path));
    EXPECT_FALSE(status_item_address("no name", ":1.9", service, path));
    EXPECT_FALSE(status_item_address("/bad//path", ":1.9", service, path));
    EXPECT_FALSE(status_item_address("/path", "", service, path));
}
