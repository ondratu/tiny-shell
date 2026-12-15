#include <gtest/gtest.h>

#include <cstdlib>

#include "wm/calendar_month.h"

using namespace tiny::wm;

namespace {

//! The days of a week of the grid as numbers
std::vector<int> week(const CalendarMonth& month, size_t index)
{
    std::vector<int> rv;
    for (const CalendarCell& cell : month.cells[index]) {
        rv.push_back(cell.day);
    }
    return rv;
}

} // namespace

TEST(CalendarMonthTest, a_month_has_the_days_of_the_neighbors_around)
{
    // December 2026 starts on Tuesday
    const CalendarMonth month =
            make_month(2026, 12, WeekStart::Monday, {2026, 12, 15});

    EXPECT_EQ(week(month, 0), (std::vector<int>{30, 1, 2, 3, 4, 5, 6}));
    EXPECT_EQ(week(month, 2), (std::vector<int>{14, 15, 16, 17, 18, 19, 20}));
    EXPECT_EQ(week(month, 4), (std::vector<int>{28, 29, 30, 31, 1, 2, 3}));
    EXPECT_EQ(week(month, 5), (std::vector<int>{4, 5, 6, 7, 8, 9, 10}));
    EXPECT_FALSE(month.cells[0][0].in_month);
    EXPECT_TRUE(month.cells[0][1].in_month);
    EXPECT_TRUE(month.cells[4][3].in_month);
    EXPECT_FALSE(month.cells[4][4].in_month);
}

TEST(CalendarMonthTest, the_week_can_start_with_sunday)
{
    const CalendarMonth month =
            make_month(2026, 12, WeekStart::Sunday, {2026, 12, 15});

    EXPECT_EQ(week(month, 0), (std::vector<int>{29, 30, 1, 2, 3, 4, 5}));
    EXPECT_EQ(week(month, 5), (std::vector<int>{3, 4, 5, 6, 7, 8, 9}));
}

TEST(CalendarMonthTest, a_month_that_starts_on_the_first_day_of_the_week)
{
    // 2024-01-01 is a Monday: the first week has no day of December
    const CalendarMonth month =
            make_month(2024, 1, WeekStart::Monday, {2024, 1, 1});

    EXPECT_EQ(week(month, 0), (std::vector<int>{1, 2, 3, 4, 5, 6, 7}));
    EXPECT_TRUE(month.cells[0][0].in_month);
    // the last cells are February
    EXPECT_EQ(week(month, 5), (std::vector<int>{5, 6, 7, 8, 9, 10, 11}));
}

TEST(CalendarMonthTest, only_today_is_marked)
{
    const CalendarMonth month =
            make_month(2026, 12, WeekStart::Monday, {2026, 12, 15});
    int marked = 0;
    for (const auto& row : month.cells) {
        for (const CalendarCell& cell : row) {
            marked += cell.today ? 1 : 0;
        }
    }

    EXPECT_EQ(marked, 1);
    EXPECT_TRUE(month.cells[2][1].today);

    // the 15th of the other month, or of the neighbor, is not today
    const CalendarMonth other =
            make_month(2026, 11, WeekStart::Monday, {2026, 12, 15});
    for (const auto& row : other.cells) {
        for (const CalendarCell& cell : row) {
            EXPECT_FALSE(cell.today);
        }
    }
}

TEST(CalendarMonthTest, the_length_of_a_month_follows_the_leap_years)
{
    EXPECT_EQ(days_in_month(2026, 2), 28);
    EXPECT_EQ(days_in_month(2024, 2), 29);
    EXPECT_EQ(days_in_month(1900, 2), 28);
    EXPECT_EQ(days_in_month(2000, 2), 29);
    EXPECT_EQ(days_in_month(2026, 12), 31);
    EXPECT_EQ(days_in_month(2026, 11), 30);
}

TEST(CalendarMonthTest, months_are_shifted_over_the_year)
{
    EXPECT_EQ(shift_month(2026, 12, 1), (CalendarDate{2027, 1, 1}));
    EXPECT_EQ(shift_month(2026, 1, -1), (CalendarDate{2025, 12, 1}));
    EXPECT_EQ(shift_month(2026, 5, 0), (CalendarDate{2026, 5, 1}));
    EXPECT_EQ(shift_month(2026, 5, -17), (CalendarDate{2024, 12, 1}));
}

TEST(CalendarMonthTest, the_day_of_the_week_counts_from_sunday)
{
    EXPECT_EQ(day_of_week({2026, 12, 15}), 2); // Tuesday
    EXPECT_EQ(day_of_week({2024, 1, 7}), 0);
    EXPECT_EQ(day_of_week({2024, 2, 29}), 4);
}

TEST(CalendarMonthTest, the_date_is_formatted_in_the_language_of_the_session)
{
    EXPECT_EQ(format_date("%Y-%m-%d", {2026, 12, 15}), "2026-12-15");
    EXPECT_EQ(format_date("%e", {2026, 12, 5}), " 5");
    EXPECT_EQ(format_date("%Y", {2026, 12, 31}), "2026");
}

TEST(CalendarMonthTest, the_names_of_the_days_start_with_the_start_of_the_week)
{
    const auto monday = day_names(WeekStart::Monday);
    const auto sunday = day_names(WeekStart::Sunday);

    ASSERT_EQ(monday.size(), 7u);
    ASSERT_EQ(sunday.size(), 7u);
    EXPECT_EQ(sunday[1], monday[0]);
    EXPECT_EQ(sunday[0], monday[6]);
    EXPECT_NE(monday[0], monday[1]);
}

TEST(CalendarMonthTest, the_date_of_a_time_is_the_local_one)
{
    const char* old = getenv("TZ");
    const std::string saved = old != nullptr ? old : "";
    setenv("TZ", "UTC", 1);
    tzset();

    EXPECT_EQ(date_of(1709633250), (CalendarDate{2024, 3, 5}));

    if (old != nullptr) {
        setenv("TZ", saved.c_str(), 1);
    } else {
        unsetenv("TZ");
    }
    tzset();
}
