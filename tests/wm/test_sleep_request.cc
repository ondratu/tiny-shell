#include <gtest/gtest.h>

#include "wm/sleep_request.h"

using tiny::wm::SleepRequest;
using Lock = SleepRequest::Lock;
using Step = SleepRequest::Step;

namespace {

const SleepRequest::Clock::time_point t0{std::chrono::hours(1)};

} // namespace

TEST(SleepRequestTest, nothing_happens_without_a_request)
{
    SleepRequest request;
    EXPECT_FALSE(request.pending());
    EXPECT_EQ(request.check(Lock::Covering, t0), Step::Wait);
    EXPECT_EQ(request.check(Lock::Failed, t0), Step::Wait);
}

TEST(SleepRequestTest, the_computer_sleeps_after_the_locked_screen_settled)
{
    SleepRequest request;
    request.begin(t0);
    EXPECT_EQ(request.check(Lock::Starting, t0), Step::Wait);
    EXPECT_EQ(request.check(Lock::Covering, t0), Step::Wait);
    EXPECT_EQ(request.check(Lock::Covering, t0 + SleepRequest::settle),
              Step::Sleep);
    EXPECT_FALSE(request.pending());
}

TEST(SleepRequestTest, a_locker_that_returned_is_as_good_as_a_covering_one)
{
    SleepRequest request;
    request.begin(t0);
    EXPECT_EQ(request.check(Lock::Returned, t0), Step::Wait);
    EXPECT_EQ(request.check(Lock::Returned, t0 + SleepRequest::settle),
              Step::Sleep);
}

TEST(SleepRequestTest, a_lock_that_failed_keeps_the_computer_awake)
{
    SleepRequest request;
    request.begin(t0);
    EXPECT_EQ(request.check(Lock::Failed, t0), Step::Abort);
    EXPECT_FALSE(request.pending());
}

TEST(SleepRequestTest, a_lock_that_never_covers_the_screen_is_given_up)
{
    SleepRequest request;
    request.begin(t0);
    EXPECT_EQ(request.check(Lock::Starting, t0 + SleepRequest::lock_timeout -
                                                    std::chrono::seconds(1)),
              Step::Wait);
    EXPECT_EQ(request.check(Lock::Starting, t0 + SleepRequest::lock_timeout),
              Step::Abort);
}

TEST(SleepRequestTest, a_lock_that_is_lost_has_to_settle_again)
{
    SleepRequest request;
    request.begin(t0);
    request.check(Lock::Covering, t0);
    request.check(Lock::Starting, t0 + SleepRequest::settle / 2);
    EXPECT_EQ(request.check(Lock::Covering, t0 + SleepRequest::settle),
              Step::Wait);
    EXPECT_EQ(request.check(Lock::Covering, t0 + 2 * SleepRequest::settle),
              Step::Sleep);
}

TEST(SleepRequestTest, a_cancelled_request_is_forgotten)
{
    SleepRequest request;
    request.begin(t0);
    request.cancel();
    EXPECT_FALSE(request.pending());
    EXPECT_EQ(request.check(Lock::Covering, t0), Step::Wait);
}

TEST(SleepRequestTest,
     a_screen_that_was_unlocked_again_keeps_the_computer_awake)
{
    SleepRequest request;
    request.begin(t0);
    EXPECT_EQ(request.check(Lock::Covering, t0), Step::Wait);
    EXPECT_EQ(request.check(Lock::Returned, t0 + std::chrono::seconds(1)),
              Step::Abort);
    EXPECT_FALSE(request.pending());
}

TEST(SleepRequestTest, a_command_that_returns_late_was_an_unlocked_lock)
{
    SleepRequest request;
    request.begin(t0);
    request.check(Lock::Starting, t0);
    EXPECT_EQ(request.check(Lock::Returned, t0 + SleepRequest::returned_limit +
                                                    std::chrono::seconds(1)),
              Step::Abort);
}

TEST(SleepRequestTest, a_new_request_forgets_the_lock_of_the_last_one)
{
    SleepRequest request;
    request.begin(t0);
    request.check(Lock::Covering, t0);
    request.cancel();
    request.begin(t0);
    EXPECT_EQ(request.check(Lock::Returned, t0), Step::Wait);
}

using tiny::wm::SleepDelay;

TEST(SleepDelayTest, nothing_is_pending_at_the_start)
{
    SleepDelay delay;
    EXPECT_FALSE(delay.pending());
    EXPECT_FALSE(delay.check(Lock::Covering, t0));
}

TEST(SleepDelayTest, the_computer_may_sleep_when_the_screen_is_drawn)
{
    SleepDelay delay;
    delay.begin(false, t0);
    EXPECT_FALSE(delay.check(Lock::Starting, t0));
    EXPECT_FALSE(delay.check(Lock::Covering, t0));
    EXPECT_FALSE(delay.check(Lock::Starting, t0 + SleepDelay::drawn));
    EXPECT_FALSE(delay.check(Lock::Covering, t0 + SleepDelay::drawn));
    EXPECT_TRUE(delay.check(Lock::Covering, t0 + 2 * SleepDelay::drawn));
    EXPECT_FALSE(delay.pending());
}

TEST(SleepDelayTest, a_lock_that_fails_holds_nothing_up)
{
    SleepDelay delay;
    delay.begin(false, t0);
    EXPECT_TRUE(delay.check(Lock::Failed, t0));
}

TEST(SleepDelayTest, the_sleep_is_not_held_up_for_ever)
{
    SleepDelay delay;
    delay.begin(false, t0);
    EXPECT_FALSE(delay.check(Lock::Returned, t0 + SleepDelay::drawn));
    EXPECT_TRUE(delay.check(Lock::Returned, t0 + SleepDelay::limit));
}

TEST(SleepDelayTest, with_the_keyboard_held_before_a_cover_proves_nothing)
{
    SleepDelay delay;
    delay.begin(true, t0);
    EXPECT_FALSE(delay.check(Lock::Covering, t0));
    EXPECT_FALSE(delay.check(Lock::Covering, t0 + 4 * SleepDelay::drawn));
    EXPECT_TRUE(delay.check(Lock::Covering, t0 + SleepDelay::limit));
    delay.begin(false, t0);
    delay.cancel();
    EXPECT_FALSE(delay.check(Lock::Failed, t0));
}
