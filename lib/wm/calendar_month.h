#pragma once

#include <array>
#include <cstddef>
#include <ctime>
#include <string>
#include <vector>

namespace tiny::wm {

//! `[panel] week_start`: the day that the columns of the calendar start with
enum class WeekStart { Monday, Sunday };

//! A day of the calendar
struct CalendarDate {
    int year = 0;
    int month = 0; //!< 1 to 12
    int day = 0;   //!< 1 to 31

    bool operator==(const CalendarDate& other) const
    {
        return year == other.year && month == other.month && day == other.day;
    }
};

//! A cell of the grid: the day of the month, which may be of a neighbor month
struct CalendarCell {
    int day = 0;
    bool in_month = false;
    bool today = false;
};

/**
 * @short The grid of a month: always six weeks, so the window does not change
 * its height when the months are changed. The days before the first and after
 * the last day are the ones of the neighbor months (`in_month` is false).
 */
struct CalendarMonth {
    static constexpr size_t weeks = 6;

    std::array<std::array<CalendarCell, 7>, weeks> cells;
};

//! The grid of the month; `today` is marked when it is in the grid
CalendarMonth make_month(int year, int month, WeekStart start,
                         const CalendarDate& today);

//! The number of days of the month of the year (28 to 31)
int days_in_month(int year, int month);

//! 0 for Sunday to 6 for Saturday
int day_of_week(const CalendarDate& date);

//! The month `delta` months from the one (it may go over the year)
CalendarDate shift_month(int year, int month, int delta);

//! The date of the local time `time`
CalendarDate date_of(std::time_t time);

/**
 * @short The date in the format of `strftime()`, in the language of the
 * session (`LC_TIME`), whatever the time zone is.
 */
std::string format_date(const std::string& format, const CalendarDate& date);

//! The names of the days for the headings of the columns, in the order of the
//! columns (`Mon`, `Tue`... or `Sun`, `Mon`...)
std::vector<std::string> day_names(WeekStart start);

} // namespace tiny::wm
