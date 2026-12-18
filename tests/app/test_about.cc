#include <gtest/gtest.h>

#include <X11/keysym.h>

#include "app/about.h"

using tiny::app::about_lines;

TEST(AboutTest, tells_the_version_the_system_the_license_and_the_address)
{
    const auto lines =
            about_lines("1.2.3", {"Test Linux 9", "Linux 6.1", "x86_64"});

    ASSERT_EQ(lines.size(), 6u);
    EXPECT_EQ(lines[0], "A small window manager and shell for X11");
    EXPECT_EQ(lines[1], "Version 1.2.3");
    EXPECT_EQ(lines[2], "Test Linux 9");
    EXPECT_EQ(lines[3], "Linux 6.1 (x86_64)");
    EXPECT_EQ(lines[4], tiny::app::about_license);
    EXPECT_EQ(lines[5], tiny::app::about_project);
}

TEST(AboutTest, an_unknown_system_is_told_and_the_kernel_is_left_out)
{
    const auto lines = about_lines("1", {});

    ASSERT_EQ(lines.size(), 5u);
    EXPECT_EQ(lines[2], "System unknown");
    EXPECT_EQ(lines[3], tiny::app::about_license);
}

TEST(AboutTest, the_kernel_without_the_machine_has_no_brackets)
{
    const auto lines = about_lines("1", {"X", "Linux 6.1", ""});

    EXPECT_EQ(lines[3], "Linux 6.1");
}

TEST(AboutMetricsTest, at_the_scale_one_the_sizes_are_the_basic_ones)
{
    const auto m = tiny::app::AboutMetrics::scaled(1);

    EXPECT_EQ(m.window_width, 380);
    EXPECT_EQ(m.logo_size, 96);
    EXPECT_EQ(m.margin, 24);
}

TEST(AboutMetricsTest, a_scale_multiplies_every_size_and_rounds)
{
    const auto m = tiny::app::AboutMetrics::scaled(1.5);

    EXPECT_EQ(m.window_width, 570);
    EXPECT_EQ(m.line_gap, 9);
    EXPECT_EQ(m.line_size, 21);
    EXPECT_EQ(m.title_size, 39);
    EXPECT_EQ(m.button_width, 180);
    EXPECT_EQ(m.button_height, 48);
}

TEST(AboutMetricsTest, a_size_is_never_less_than_a_pixel)
{
    const auto m = tiny::app::AboutMetrics::scaled(0.001);

    EXPECT_EQ(m.line_gap, 1);
    EXPECT_EQ(m.window_width, 1);
}

TEST(AboutMetricsTest, the_window_is_as_high_as_its_parts_and_lines)
{
    const auto m = tiny::app::AboutMetrics::scaled(1);

    // margin, logo, margin, title, gap, the lines, margin, button, margin
    EXPECT_EQ(m.window_height(0), 24 + 96 + 24 + 26 + 6 + 24 + 32 + 24);
    EXPECT_EQ(m.window_height(5), m.window_height(0) + 5 * (14 + 6));
}

TEST(AboutMetricsTest, the_button_is_in_the_middle_above_the_bottom_margin)
{
    const auto m = tiny::app::AboutMetrics::scaled(1);

    const tiny::Rect r = m.button(380, 400);

    EXPECT_EQ(r.x, (380 - 120) / 2);
    EXPECT_EQ(r.y, 400 - 24 - 32);
    EXPECT_EQ(r.width, 120);
    EXPECT_EQ(r.height, 32);
}

TEST(AboutClosesTest, escape_and_return_close_the_window)
{
    EXPECT_TRUE(tiny::app::about_closes(XK_Escape, false));
    EXPECT_TRUE(tiny::app::about_closes(XK_Return, false));
    EXPECT_TRUE(tiny::app::about_closes(XK_KP_Enter, false));
}

TEST(AboutClosesTest, q_and_w_close_it_with_control_only)
{
    EXPECT_TRUE(tiny::app::about_closes(XK_q, true));
    EXPECT_TRUE(tiny::app::about_closes(XK_w, true));
    EXPECT_FALSE(tiny::app::about_closes(XK_q, false));
    EXPECT_FALSE(tiny::app::about_closes(XK_w, false));
}

TEST(AboutClosesTest, other_keys_do_not)
{
    EXPECT_FALSE(tiny::app::about_closes(XK_a, true));
    EXPECT_FALSE(tiny::app::about_closes(XK_space, false));
    EXPECT_FALSE(tiny::app::about_closes(NoSymbol, false));
}
