#include "wm_helpers.h"

#include "wm/osd.h"

using tiny::wm::Osd;
using tiny::wm::OsdContent;
using namespace std::chrono_literals;

TEST(OsdLayoutTest, has_the_icon_the_bar_and_the_text_side_by_side)
{
    OsdContent content;
    content.icon = "audio-volume-high";
    content.level = 0.5;
    const auto layout = tiny::wm::osd_layout(content, 30, 40);
    EXPECT_GT(layout.icon_size, 0);
    EXPECT_GE(layout.bar_x, layout.icon_x + layout.icon_size);
    EXPECT_GE(layout.text_x, layout.bar_x + layout.bar_width);
    EXPECT_GE(layout.width, layout.text_x + 40);
    EXPECT_GT(layout.height, 30);
}

TEST(OsdLayoutTest, leaves_out_what_there_is_not)
{
    OsdContent content;
    content.text = "off";
    const auto text = tiny::wm::osd_layout(content, 30, 40);
    EXPECT_EQ(text.icon_size, 0);
    EXPECT_EQ(text.bar_width, 0);
    EXPECT_EQ(text.text_x, text.icon_x);
    content.text.clear();
    content.icon = "audio-volume-muted";
    const auto icon = tiny::wm::osd_layout(content, 30, 0);
    EXPECT_EQ(icon.width, icon.height); // round, the icon in the middle
    EXPECT_NEAR(icon.icon_x + icon.icon_size / 2.0, icon.width / 2.0, 1);
    content.level = 1.0;
    EXPECT_GT(tiny::wm::osd_layout(content, 30, 0).bar_width, 0);
}

TEST(OsdPlaceTest, is_at_the_bottom_of_the_area_in_the_middle)
{
    const tiny::Rect at = tiny::wm::osd_place({100, 30, 800, 500}, 200, 40, 20);
    EXPECT_EQ(at.x, 400);
    EXPECT_EQ(at.y, 30 + 500 - 40 - 20);
    // an area that is lower than the display
    EXPECT_EQ(tiny::wm::osd_place({0, 7, 800, 30}, 200, 40, 20).y, 7);
}

TEST(OsdFilledTest, stays_inside_of_the_bar)
{
    EXPECT_EQ(tiny::wm::osd_filled(200, 0.5), 100);
    EXPECT_EQ(tiny::wm::osd_filled(200, 1.7), 200);
    EXPECT_EQ(tiny::wm::osd_filled(200, -1), 0);
    EXPECT_EQ(tiny::wm::osd_filled(200, 0.0 / 0.0), 0);
}

class OsdTest : public ::testing::Test {
  protected:
    OsdTest()
    {
        osd.realize(root_window(), 0, 0);
        content.level = 0.5;
        content.text = "50 %";
    }

    bool shown() { return attributes_of(osd).map_state != IsUnmapped; }

    const WidgetFont font;
    const ShellFonts shell_fonts;
    tiny::Timers timers;
    Osd osd{timers, nullptr};
    OsdContent content;
    const tiny::Rect area{0, 0, 800, 600};
};

TEST_F(OsdTest, shows_itself_over_the_screen_and_goes_away_by_itself)
{
    const auto now = tiny::Timers::Clock::now();
    osd.show(content, area, 1000ms);
    ASSERT_TRUE(shown());
    const XWindowAttributes at = attributes_of(osd);
    EXPECT_TRUE(at.override_redirect);
    EXPECT_NEAR(at.x + at.width / 2.0, 400, 1);
    EXPECT_LT(at.y + at.height, 600);
    EXPECT_GT(at.y, 400);
    timers.run_due(now + 500ms);
    EXPECT_TRUE(shown());
    timers.run_due(now + 2000ms);
    EXPECT_FALSE(shown());
}

TEST_F(OsdTest, a_new_call_changes_it_and_starts_its_time_again)
{
    osd.show(content, area, 1000ms);
    content.level = 0.8;
    osd.show(content, area, 60000ms);
    EXPECT_EQ(osd.get_content().level.value_or(-1), 0.8);
    timers.run_due(tiny::Timers::Clock::now() + 2000ms);
    EXPECT_TRUE(shown());
    osd.hide();
    EXPECT_FALSE(shown());
    EXPECT_TRUE(timers.empty());
}

TEST_F(OsdTest, the_filled_part_of_the_bar_is_drawn_in_the_color_of_the_text)
{
    osd.show(content, area);
    const XWindowAttributes at = attributes_of(osd);
    const Image image(osd.get_window(), at.width, at.height);
    const auto& layout = osd.placed();
    const int y = at.height / 2;
    const auto fg = tiny::wm::shell_theme.panel_widgets.normal_fg;
    EXPECT_EQ(image.at(layout.bar_x + layout.bar_width / 4, y), fg);
    EXPECT_NE(image.at(layout.bar_x + layout.bar_width * 3 / 4, y), fg);
}

TEST_F(OsdTest, a_text_that_is_too_long_is_shortened_to_the_area)
{
    content.text = std::string(100000, 'x');
    osd.show(content, {0, 0, 500, 400});
    const XWindowAttributes at = attributes_of(osd);
    EXPECT_LE(at.width, 500);
    EXPECT_GE(at.x, 0);
    EXPECT_LT(osd.get_content().text.size(), 400u);
}

TEST_F(OsdTest, draws_the_icons_of_the_shell)
{
    tiny::wm::SymbolicIcons icons(tiny::get_display(), root_window(), {"data"});
    Osd drawn(timers, &icons);
    drawn.realize(root_window(), 0, 0);
    content = {};
    content.icon = "audio-volume-low";
    content.icon_under = "audio-volume-high";
    drawn.show(content, area);
    const XWindowAttributes at = attributes_of(drawn);
    const Image image(drawn.get_window(), at.width, at.height);
    const auto bg = tiny::wm::shell_theme.panel_widgets.normal_bg;
    int painted = 0;
    for (int y = 0; y < at.height; ++y) {
        for (int x = 0; x < at.width; ++x) {
            painted += image.at(x, y) != bg ? 1 : 0;
        }
    }
    EXPECT_GT(painted, 20);
}

TEST_F(OsdTest, an_osd_that_is_not_realized_says_so)
{
    Osd other(timers, nullptr);
    testing::internal::CaptureStderr();
    other.show(content, area);
    EXPECT_NE(testing::internal::GetCapturedStderr().find("realized"),
              std::string::npos);
}
