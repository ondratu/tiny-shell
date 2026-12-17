#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

#include "wm/notification_store.h"

using std::chrono::milliseconds;
using tiny::wm::CloseReason;
using tiny::wm::Notification;
using tiny::wm::NotificationStore;
using Clock = NotificationStore::Clock;

namespace {

Notification note(const std::string& sender, const std::string& summary,
                  milliseconds timeout = milliseconds(5000))
{
    Notification n;
    n.sender = sender;
    n.summary = summary;
    n.timeout = timeout;
    return n;
}

class NotificationStoreTest : public ::testing::Test {
  protected:
    void SetUp() override { watch(store); }

    void watch(NotificationStore& s)
    {
        s.on_closed = [this](const Notification& n, CloseReason reason) {
            closed.emplace_back(n.id, reason);
        };
        s.on_changed = [this] { ++changes; };
    }

    std::vector<uint32_t> ids() const
    {
        std::vector<uint32_t> rv;
        for (const auto& entry : store.entries()) {
            rv.push_back(entry.notification.id);
        }
        return rv;
    }

    NotificationStore store;
    Clock::time_point t0 = Clock::now();
    std::vector<std::pair<uint32_t, CloseReason>> closed;
    int changes = 0;
};

} // namespace

TEST_F(NotificationStoreTest, a_new_notification_gets_a_number_and_a_popup)
{
    const uint32_t a = store.add(note(":1.1", "one"), 0, t0);
    const uint32_t b = store.add(note(":1.1", "two"), 0, t0);
    EXPECT_NE(a, 0u);
    EXPECT_NE(a, b);
    EXPECT_EQ(store.count(), 2u);
    ASSERT_NE(store.find(a), nullptr);
    EXPECT_EQ(store.find(a)->notification.id, a);
    EXPECT_TRUE(store.find(a)->popup);
    EXPECT_EQ(store.find(99), nullptr);
    EXPECT_EQ(changes, 2);
}

TEST_F(NotificationStoreTest, the_number_given_by_a_program_is_not_trusted)
{
    Notification n = note(":1.1", "one");
    n.id = 77;
    const uint32_t id = store.add(n, 0, t0);
    EXPECT_NE(id, 77u);
    EXPECT_EQ(store.find(77), nullptr);
}

TEST_F(NotificationStoreTest, the_numbers_wrap_around_without_zero)
{
    NotificationStore wrapping(UINT32_MAX);
    EXPECT_EQ(wrapping.add(note(":1.1", "a"), 0, t0), UINT32_MAX);
    EXPECT_EQ(wrapping.add(note(":1.1", "b"), 0, t0), 1u);
    EXPECT_EQ(wrapping.add(note(":1.1", "c"), 0, t0), 2u);
}

TEST_F(NotificationStoreTest, replacing_keeps_the_number_and_shows_it_again)
{
    const uint32_t a = store.add(note(":1.1", "50 %"), 0, t0);
    store.add(note(":1.2", "other"), 0, t0);
    store.expire(t0 + milliseconds(6000)); // both popups are gone
    closed.clear();

    const uint32_t again =
            store.add(note(":1.1", "60 %"), a, t0 + milliseconds(7000));
    EXPECT_EQ(again, a);
    EXPECT_EQ(store.count(), 2u);
    EXPECT_EQ(store.find(a)->notification.summary, "60 %");
    EXPECT_TRUE(store.find(a)->popup);
    // the new one is the newest
    EXPECT_EQ(ids().back(), a);
    // and its time starts again
    store.expire(t0 + milliseconds(11000));
    EXPECT_TRUE(store.find(a)->popup);
    store.expire(t0 + milliseconds(12001));
    EXPECT_FALSE(store.find(a)->popup);
}

TEST_F(NotificationStoreTest, only_the_program_of_a_notification_replaces_it)
{
    const uint32_t a = store.add(note(":1.1", "mine"), 0, t0);
    const uint32_t b = store.add(note(":1.2", "not yours"), a, t0);
    EXPECT_NE(b, a);
    EXPECT_EQ(store.find(a)->notification.summary, "mine");
    EXPECT_EQ(store.count(), 2u);
}

TEST_F(NotificationStoreTest, replacing_what_is_not_there_makes_a_new_one)
{
    const uint32_t id = store.add(note(":1.1", "x"), 4242, t0);
    EXPECT_NE(id, 4242u);
    EXPECT_EQ(store.count(), 1u);
}

TEST_F(NotificationStoreTest, a_popup_ends_with_its_time_and_stays_in_the_list)
{
    const uint32_t a = store.add(note(":1.1", "a", milliseconds(3000)), 0, t0);
    store.expire(t0 + milliseconds(2999));
    EXPECT_TRUE(store.find(a)->popup);
    EXPECT_TRUE(closed.empty());

    store.expire(t0 + milliseconds(3000));
    ASSERT_NE(store.find(a), nullptr);
    EXPECT_FALSE(store.find(a)->popup);
    // the program is not told: the notification is still there for the user
    EXPECT_TRUE(closed.empty());
    store.expire(t0 + milliseconds(9000));
    EXPECT_TRUE(closed.empty());
}

TEST_F(NotificationStoreTest, a_notification_without_a_time_stays_a_popup)
{
    const uint32_t a = store.add(note(":1.1", "a", milliseconds(0)), 0, t0);
    EXPECT_FALSE(store.next_expiry());
    store.expire(t0 + std::chrono::hours(100));
    EXPECT_TRUE(store.find(a)->popup);
    EXPECT_TRUE(closed.empty());
}

TEST_F(NotificationStoreTest, a_transient_notification_goes_with_its_popup)
{
    Notification n = note(":1.1", "t", milliseconds(1000));
    n.transient = true;
    const uint32_t a = store.add(n, 0, t0);
    store.expire(t0 + milliseconds(1000));
    EXPECT_EQ(store.find(a), nullptr);
    EXPECT_EQ(store.count(), 0u);
    ASSERT_EQ(closed.size(), 1u);
    EXPECT_EQ(closed[0].second, CloseReason::Expired);
}

TEST_F(NotificationStoreTest, the_next_end_is_the_earliest_of_the_popups)
{
    EXPECT_FALSE(store.next_expiry());
    store.add(note(":1.1", "a", milliseconds(5000)), 0, t0);
    store.add(note(":1.1", "b", milliseconds(2000)), 0, t0);
    store.add(note(":1.1", "c", milliseconds(0)), 0, t0);
    ASSERT_TRUE(store.next_expiry());
    EXPECT_EQ(store.next_expiry().value_or(t0), t0 + milliseconds(2000));
    store.expire(t0 + milliseconds(2000));
    EXPECT_EQ(store.next_expiry().value_or(t0), t0 + milliseconds(5000));
    store.expire(t0 + milliseconds(5000));
    EXPECT_FALSE(store.next_expiry());
}

TEST_F(NotificationStoreTest, closing_a_popup_tells_the_program_why)
{
    const uint32_t a = store.add(note(":1.1", "a"), 0, t0);
    EXPECT_TRUE(store.close(a, CloseReason::Dismissed));
    EXPECT_EQ(store.count(), 0u);
    ASSERT_EQ(closed.size(), 1u);
    EXPECT_EQ(closed[0], std::make_pair(a, CloseReason::Dismissed));
    EXPECT_FALSE(store.close(a, CloseReason::Dismissed)); // already gone
    EXPECT_EQ(closed.size(), 1u);
}

TEST_F(NotificationStoreTest, dismissing_one_from_the_list_tells_the_program)
{
    const uint32_t a = store.add(note(":1.1", "a", milliseconds(1000)), 0, t0);
    store.expire(t0 + milliseconds(1000));
    ASSERT_TRUE(closed.empty());
    EXPECT_TRUE(store.close(a, CloseReason::Dismissed));
    ASSERT_EQ(closed.size(), 1u);
    EXPECT_EQ(closed[0], std::make_pair(a, CloseReason::Dismissed));
    EXPECT_EQ(store.count(), 0u);
}

TEST_F(NotificationStoreTest, a_program_closes_only_its_own)
{
    const uint32_t a = store.add(note(":1.1", "a"), 0, t0);
    EXPECT_FALSE(store.close(a, CloseReason::Closed, ":1.2"));
    EXPECT_EQ(store.count(), 1u);
    EXPECT_TRUE(store.close(a, CloseReason::Closed, ":1.1"));
    EXPECT_EQ(store.count(), 0u);
    EXPECT_FALSE(store.close(0, CloseReason::Closed));
}

TEST_F(NotificationStoreTest, clearing_tells_the_programs_and_empties_the_list)
{
    store.add(note(":1.1", "a"), 0, t0);
    store.add(note(":1.1", "b", milliseconds(1000)), 0, t0);
    store.expire(t0 + milliseconds(1000)); // b is in the list only
    store.clear();
    EXPECT_EQ(store.count(), 0u);
    ASSERT_EQ(closed.size(), 2u); // also the one that is not a popup now
    EXPECT_EQ(closed[0].second, CloseReason::Dismissed);
    const int before = changes;
    store.clear(); // nothing to do, nothing to tell
    EXPECT_EQ(changes, before);
}

TEST_F(NotificationStoreTest, a_program_that_sends_too_many_loses_its_oldest)
{
    const uint32_t first = store.add(note(":1.1", "0"), 0, t0);
    const uint32_t other = store.add(note(":1.2", "other"), 0, t0);
    for (size_t i = 1; i < NotificationStore::max_per_sender; ++i) {
        store.add(note(":1.1", std::to_string(i)), 0, t0);
    }
    EXPECT_NE(store.find(first), nullptr);
    closed.clear();

    store.add(note(":1.1", "one more"), 0, t0);
    EXPECT_EQ(store.find(first), nullptr);
    ASSERT_EQ(closed.size(), 1u);
    EXPECT_EQ(closed[0], std::make_pair(first, CloseReason::Undefined));
    EXPECT_NE(store.find(other), nullptr); // the others are not touched
    EXPECT_EQ(store.count(), NotificationStore::max_per_sender + 1);
}

TEST_F(NotificationStoreTest, the_list_has_a_size_that_is_not_gone_over)
{
    // many programs, each within its own limit
    for (size_t i = 0; i < NotificationStore::max_total + 30; ++i) {
        store.add(note(":1." + std::to_string(i), "x"), 0, t0);
    }
    EXPECT_EQ(store.count(), NotificationStore::max_total);
    // the oldest were pushed out, the newest are there
    EXPECT_EQ(store.entries().back().notification.sender,
              ":1." + std::to_string(NotificationStore::max_total + 29));
    EXPECT_EQ(store.entries().front().notification.sender, ":1.30");
}

TEST_F(NotificationStoreTest, a_flood_of_replacements_does_not_grow_the_list)
{
    const uint32_t id = store.add(note(":1.1", "0"), 0, t0);
    for (int i = 1; i < 1000; ++i) {
        EXPECT_EQ(store.add(note(":1.1", std::to_string(i)), id, t0), id);
    }
    EXPECT_EQ(store.count(), 1u);
}

TEST_F(NotificationStoreTest, a_function_that_looks_sees_a_whole_store)
{
    const uint32_t a = store.add(note(":1.1", "a"), 0, t0);
    size_t seen = 99;
    store.on_closed = [&](const Notification&, CloseReason) {
        seen = store.count();
    };
    store.close(a, CloseReason::Closed);
    EXPECT_EQ(seen, 0u);
}

TEST_F(NotificationStoreTest,
       do_not_disturb_keeps_new_notifications_off_the_popups)
{
    const uint32_t before = store.add(note(":1.1", "before"), 0, t0);
    store.set_quiet(true);
    EXPECT_TRUE(store.quiet());
    // the popup that was shown goes, the notification waits in the list
    EXPECT_FALSE(store.find(before)->popup);
    EXPECT_FALSE(store.next_expiry());

    const uint32_t during = store.add(note(":1.1", "during"), 0, t0);
    ASSERT_NE(store.find(during), nullptr);
    EXPECT_FALSE(store.find(during)->popup);
    EXPECT_EQ(store.count(), 2u);

    // a replaced one is quiet as well
    const uint32_t again = store.add(note(":1.1", "again"), during, t0);
    EXPECT_EQ(again, during);
    EXPECT_FALSE(store.find(during)->popup);

    // the end of it does not bring the waiting ones back as popups
    store.set_quiet(false);
    EXPECT_FALSE(store.find(during)->popup);
    EXPECT_TRUE(store.add(note(":1.1", "after"), 0, t0) != 0);
    EXPECT_TRUE(store.entries().back().popup);
}

TEST_F(NotificationStoreTest,
       a_critical_notification_is_a_popup_in_do_not_disturb)
{
    Notification urgent = note(":1.1", "urgent");
    urgent.urgency = tiny::wm::Urgency::Critical;
    const uint32_t shown = store.add(urgent, 0, t0);
    store.set_quiet(true);
    EXPECT_TRUE(store.find(shown)->popup);

    const uint32_t later = store.add(urgent, 0, t0);
    EXPECT_TRUE(store.find(later)->popup);
    const uint32_t normal = store.add(note(":1.1", "normal"), 0, t0);
    EXPECT_FALSE(store.find(normal)->popup);
}

TEST_F(NotificationStoreTest, do_not_disturb_tells_only_when_a_popup_goes)
{
    store.set_quiet(true); // nothing to end
    EXPECT_EQ(changes, 0);
    store.set_quiet(false);
    store.add(note(":1.1", "one"), 0, t0);
    changes = 0;
    store.set_quiet(true);
    EXPECT_EQ(changes, 1);
    store.set_quiet(true); // no change
    EXPECT_EQ(changes, 1);
}
