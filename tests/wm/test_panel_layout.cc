#include <gtest/gtest.h>

#include "wm/panel_layout.h"

using tiny::wm::ClockPosition;
using tiny::wm::layout_panel;
using tiny::wm::PanelGroup;
using tiny::wm::PanelPlaces;

namespace {

using Places = std::vector<std::optional<int>>;
constexpr auto none = std::nullopt;

} // namespace

TEST(PanelLayoutTest, the_clock_is_in_the_middle)
{
    const PanelPlaces places = layout_panel(
            1001, 100, {{PanelGroup::Clock, 101}}, ClockPosition::Center, 30);

    EXPECT_EQ(places.x, (Places{450}));
    EXPECT_FALSE(places.more_x);
}

TEST(PanelLayoutTest, the_clock_at_the_left_is_after_the_left_widgets)
{
    const PanelPlaces places = layout_panel(
            1001, 100, {{PanelGroup::Clock, 80}, {PanelGroup::Left, 50}},
            ClockPosition::Left, 30);

    EXPECT_EQ(places.x, (Places{150, 100}));
}

TEST(PanelLayoutTest, the_clock_at_the_right_is_at_the_edge)
{
    const PanelPlaces places = layout_panel(
            1001, 100, {{PanelGroup::Indicators, 40}, {PanelGroup::Clock, 80}},
            ClockPosition::Right, 30);

    EXPECT_EQ(places.x, (Places{880, 920}));
}

TEST(PanelLayoutTest, the_groups_are_in_their_order_whatever_the_order_given)
{
    const PanelPlaces places = layout_panel(1001, 100,
                                            {{PanelGroup::Tray, 10},
                                             {PanelGroup::Plugins, 20},
                                             {PanelGroup::Keyboard, 30},
                                             {PanelGroup::Indicators, 40},
                                             {PanelGroup::Indicators, 50}},
                                            ClockPosition::Center, 30);

    // from the edge: 40, 50, 30, 20, 10
    EXPECT_EQ(places.x, (Places{850, 860, 880, 960, 910}));
}

TEST(PanelLayoutTest, the_last_plugins_are_left_out_before_the_tray)
{
    // room: 329 - 50 - 30 (the button) = 249: 2 * 20 and 2 * 100 of 3 * 100
    const PanelPlaces places = layout_panel(330, 50,
                                            {{PanelGroup::Plugins, 100},
                                             {PanelGroup::Plugins, 100},
                                             {PanelGroup::Plugins, 100},
                                             {PanelGroup::Tray, 20},
                                             {PanelGroup::Tray, 20}},
                                            ClockPosition::Center, 30);

    EXPECT_EQ(places.x, (Places{229, 129, none, 109, 89}));
    EXPECT_EQ(places.more_x, 59); // left of the last one shown
}

TEST(PanelLayoutTest, a_plugin_that_would_fit_is_not_shown_after_one_that_does)
{
    const PanelPlaces places = layout_panel(300, 50,
                                            {{PanelGroup::Plugins, 200},
                                             {PanelGroup::Plugins, 100},
                                             {PanelGroup::Plugins, 10}},
                                            ClockPosition::Center, 30);

    EXPECT_EQ(places.x, (Places{99, none, none}));
    EXPECT_EQ(places.more_x, 69);
}

TEST(PanelLayoutTest, the_status_and_the_keyboard_are_never_left_out)
{
    const PanelPlaces places = layout_panel(200, 20,
                                            {{PanelGroup::Indicators, 100},
                                             {PanelGroup::Keyboard, 40},
                                             {PanelGroup::Plugins, 40}},
                                            ClockPosition::Center, 30);

    EXPECT_EQ(places.x, (Places{99, 59, none}));
    EXPECT_EQ(places.more_x, 29);
}

TEST(PanelLayoutTest, the_centered_clock_stays_when_something_can_be_left_out)
{
    const PanelPlaces places = layout_panel(1001, 100,
                                            {{PanelGroup::Clock, 101},
                                             {PanelGroup::Plugins, 300},
                                             {PanelGroup::Plugins, 300}},
                                            ClockPosition::Center, 30);

    EXPECT_EQ(places.x, (Places{450, 700, none}));
    EXPECT_EQ(places.more_x, 670);
}

TEST(PanelLayoutTest, the_centered_clock_gives_way_to_what_must_be_shown)
{
    // the status needs 250 of the 400, the clock in the middle leaves 150
    const PanelPlaces places = layout_panel(
            401, 50, {{PanelGroup::Clock, 101}, {PanelGroup::Indicators, 250}},
            ClockPosition::Center, 30);

    EXPECT_EQ(places.x, (Places{50, 150}));
}

TEST(PanelLayoutTest, a_small_widget_does_not_move_the_clock_for_the_button)
{
    // right of the clock in the middle: 200 - 151 = 49; 40 fits, the button
    // of 60 would not
    const PanelPlaces places = layout_panel(
            201, 0, {{PanelGroup::Clock, 101}, {PanelGroup::Plugins, 40}},
            ClockPosition::Center, 60);

    EXPECT_EQ(places.x, (Places{50, 160}));
    EXPECT_FALSE(places.more_x);
}

TEST(PanelLayoutTest, the_clock_does_not_cover_the_left_widgets)
{
    const PanelPlaces places = layout_panel(
            301, 140, {{PanelGroup::Clock, 101}}, ClockPosition::Center, 30);

    EXPECT_EQ(places.x, (Places{140}));
}

TEST(PanelLayoutTest, a_very_narrow_panel_has_no_button_over_the_clock)
{
    const PanelPlaces places = layout_panel(300, 140,
                                            {{PanelGroup::Clock, 101},
                                             {PanelGroup::Indicators, 100},
                                             {PanelGroup::Plugins, 40}},
                                            ClockPosition::Center, 30);

    EXPECT_EQ(places.x, (Places{140, 199, none}));
    EXPECT_FALSE(places.more_x);
}
