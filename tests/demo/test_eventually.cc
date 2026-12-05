#include <gtest/gtest.h>

#include <optional>

#include "demo/eventually.h"

using namespace std::chrono_literals;

namespace {

//! Run the timers step by step, as the time goes
void pass(tiny::Timers& timers, std::chrono::milliseconds time)
{
    auto now = tiny::Timers::Clock::now();
    for (auto left = time; left > 0ms; left -= tiny::demo::look_every) {
        now += tiny::demo::look_every * 2;
        timers.run_due(now);
    }
}

} // namespace

TEST(DemoEventuallyTest, it_looks_until_it_holds)
{
    tiny::Timers timers;
    int looked = 0;
    std::optional<bool> held;
    tiny::demo::eventually(
            timers, [&looked] { return ++looked == 3; },
            [&held](bool h) { held = h; }, 1s);
    EXPECT_EQ(looked, 0);
    pass(timers, 500ms);
    EXPECT_EQ(looked, 3);
    EXPECT_EQ(held, true);
    EXPECT_TRUE(timers.empty());
}

TEST(DemoEventuallyTest, it_gives_up_after_the_limit)
{
    tiny::Timers timers;
    int looked = 0;
    std::optional<bool> held;
    tiny::demo::eventually(
            timers,
            [&looked] {
                ++looked;
                return false;
            },
            [&held](bool h) { held = h; }, 200ms);
    pass(timers, 1s);
    EXPECT_EQ(looked, 4);
    EXPECT_EQ(held, false);
    EXPECT_TRUE(timers.empty());
}
