#include <gtest/gtest.h>

#include <vector>

#include "wm/day_night.h"

using namespace std::chrono_literals;
using tiny::Variant;
using tiny::wm::Config;
using tiny::wm::DayNight;

namespace {

class DayNightTest : public ::testing::Test {
  protected:
    DayNightTest():
        night(
                timers,
                [this](Variant v) {
                    applied.push_back(v);
                    in_use = v;
                },
                [this] { return in_use; }, [this] { return minutes; })
    {
        night.set_times(7 * 60, 19 * 60);
    }

    //! A minute later by the clock of the test; the timers look at it
    void pass(int by)
    {
        minutes = (minutes + by) % (24 * 60);
        now += std::chrono::minutes(by) +
               1s; // the timer was set a little later
        timers.run_due(now);
    }

    tiny::Timers timers;
    int minutes = 12 * 60;
    Variant in_use = Variant::Dark;
    std::vector<Variant> applied;
    tiny::Timers::Clock::time_point now = tiny::Timers::Clock::now();
    DayNight night;
};

} // namespace

using tiny::wm::style_at;
TEST(StyleAtTest, the_day_is_light_and_the_rest_is_dark)
{
    Config config;
    config.light_from = 7 * 60;
    config.light_to = 19 * 60;
    EXPECT_EQ(style_at(config, 0), Variant::Dark);
    EXPECT_EQ(style_at(config, 7 * 60 - 1), Variant::Dark);
    EXPECT_EQ(style_at(config, 7 * 60), Variant::Light);
    EXPECT_EQ(style_at(config, 19 * 60 - 1), Variant::Light);
    EXPECT_EQ(style_at(config, 19 * 60), Variant::Dark);
    EXPECT_EQ(style_at(config, 23 * 60 + 59), Variant::Dark);
}

TEST(StyleAtTest, a_light_time_can_go_over_midnight)
{
    Config config;
    config.light_from = 20 * 60; // a night worker
    config.light_to = 6 * 60;
    EXPECT_EQ(style_at(config, 21 * 60), Variant::Light);
    EXPECT_EQ(style_at(config, 2 * 60), Variant::Light);
    EXPECT_EQ(style_at(config, 6 * 60), Variant::Dark);
    EXPECT_EQ(style_at(config, 12 * 60), Variant::Dark);
    EXPECT_EQ(style_at(config, 20 * 60), Variant::Light);
}

TEST_F(DayNightTest, following_gives_the_style_of_the_time_at_once)
{
    EXPECT_FALSE(night.following());
    night.follow();
    EXPECT_TRUE(night.following());
    EXPECT_EQ(applied, std::vector<Variant>{Variant::Light});
}

TEST_F(DayNightTest, a_style_that_fits_is_not_applied_again)
{
    in_use = Variant::Light;
    night.follow();
    pass(1);
    pass(1);
    EXPECT_TRUE(applied.empty());
}

TEST_F(DayNightTest, the_dusk_changes_the_style_once)
{
    minutes = 18 * 60 + 58;
    night.follow();
    applied.clear();
    pass(1);
    EXPECT_TRUE(applied.empty());
    pass(1); // 19:00
    EXPECT_EQ(applied, std::vector<Variant>{Variant::Dark});
    pass(1);
    EXPECT_EQ(applied.size(), 1u);
}

TEST_F(DayNightTest, a_style_chosen_by_hand_stays_until_the_next_change)
{
    night.follow(); // noon: light
    applied.clear();
    in_use = Variant::Dark; // a click of the plugin Theme (it does stop(), but
                            // a hand on the style of the shell may not)
    pass(1);
    EXPECT_TRUE(applied.empty());
    minutes = 18 * 60 + 59;
    pass(1);
    EXPECT_EQ(applied, std::vector<Variant>{Variant::Dark});
}

TEST_F(DayNightTest, stopping_leaves_the_style_and_the_clock)
{
    night.follow();
    applied.clear();
    night.stop();
    EXPECT_FALSE(night.following());
    minutes = 23 * 60;
    pass(1);
    EXPECT_TRUE(applied.empty());
    EXPECT_TRUE(timers.empty());
}

TEST_F(DayNightTest, following_again_uses_the_new_times)
{
    night.follow();
    applied.clear();
    night.set_times(13 * 60, 14 * 60); // it is dark now
    night.follow();
    EXPECT_EQ(applied, std::vector<Variant>{Variant::Dark});
}

TEST_F(DayNightTest, a_clock_that_jumps_is_caught_up_at_the_next_look)
{
    night.follow();
    applied.clear();
    minutes = 22 * 60; // a suspend over the evening
    pass(1);
    EXPECT_EQ(applied, std::vector<Variant>{Variant::Dark});
}
