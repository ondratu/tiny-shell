#include <gtest/gtest.h>

#include <algorithm>
#include <string>

#include "demo/tray_menu.h"

using tiny::demo::TrayMenu;

TEST(TrayMenuTest, the_entries_have_labels)
{
    EXPECT_EQ(std::string(TrayMenu::label(TrayMenu::say_hello)), "Say hello");
    EXPECT_EQ(std::string(TrayMenu::label(TrayMenu::checked)), "Checked");
    EXPECT_EQ(std::string(TrayMenu::label(TrayMenu::remove)), "Remove icon");
    EXPECT_EQ(std::string(TrayMenu::label(TrayMenu::separator)), "");
    EXPECT_FALSE(TrayMenu::is_entry(0));
    EXPECT_FALSE(TrayMenu::is_entry(5));
}

TEST(TrayMenuTest, the_picture_is_a_ring_on_a_transparent_square)
{
    const auto picture = tiny::demo::tray_picture(22);
    ASSERT_EQ(picture.size(), 22u * 22u);
    EXPECT_EQ(picture.front(), 0u);              // the corner
    EXPECT_EQ(picture[11 * 22 + 11], 0u);        // the middle
    EXPECT_EQ(picture[11 * 22 + 1], 0xffff7800); // the ring
    EXPECT_TRUE(tiny::demo::tray_picture(-1).empty());
}
