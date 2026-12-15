#include "wm/calendar_month.h"

#include <ctime>

namespace tiny::wm {

namespace {

//! The date as `struct tm` at noon, with the weekday filled in
std::tm to_tm(const CalendarDate& date)
{
    std::tm rv{};
    rv.tm_year = date.year - 1900;
    rv.tm_mon = date.month - 1;
    rv.tm_mday = date.day;
    rv.tm_hour = 12; // far from the midnight where a change of time could
                     // move the day
    rv.tm_isdst = -1;
    std::mktime(&rv); // normalizes the date and sets tm_wday
    return rv;
}

} // namespace

int days_in_month(int year, int month)
{
    static constexpr int days[] = {31, 28, 31, 30, 31, 30,
                                   31, 31, 30, 31, 30, 31};
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return days[month - 1] + (month == 2 && leap ? 1 : 0);
}

int day_of_week(const CalendarDate& date)
{
    return to_tm(date).tm_wday;
}

CalendarDate shift_month(int year, int month, int delta)
{
    const int index = year * 12 + (month - 1) + delta;
    return {index / 12, index % 12 + 1, 1};
}

CalendarDate date_of(std::time_t time)
{
    std::tm local{};
    if (localtime_r(&time, &local) == nullptr) {
        return {1970, 1, 1};
    }
    return {local.tm_year + 1900, local.tm_mon + 1, local.tm_mday};
}

CalendarMonth make_month(int year, int month, WeekStart start,
                         const CalendarDate& today)
{
    const int first_column = (day_of_week({year, month, 1}) +
                              (start == WeekStart::Monday ? 6 : 0)) %
                             7;
    const CalendarDate before = shift_month(year, month, -1);
    const int before_days = days_in_month(before.year, before.month);
    const int days = days_in_month(year, month);

    CalendarMonth rv;
    for (size_t i = 0; i < CalendarMonth::weeks * 7; ++i) {
        // the 1st is at first_column
        const int day = static_cast<int>(i) - first_column + 1;
        CalendarCell& cell = rv.cells[i / 7][i % 7];
        if (day < 1) {
            cell.day = before_days + day;
        } else if (day > days) {
            cell.day = day - days;
        } else {
            cell.day = day;
            cell.in_month = true;
            cell.today = today == CalendarDate{year, month, day};
        }
    }
    return rv;
}

std::string format_date(const std::string& format, const CalendarDate& date)
{
    const std::tm tm = to_tm(date);
    char buffer[256];
    // the format is ours, not the user's
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
    const size_t size = strftime(buffer, sizeof(buffer), format.c_str(), &tm);
#pragma GCC diagnostic pop
    return {buffer, size};
}

std::vector<std::string> day_names(WeekStart start)
{
    std::vector<std::string> rv;
    rv.reserve(7);
    // 2024-01-07 is a Sunday
    const int first = start == WeekStart::Sunday ? 7 : 1;
    for (int i = 0; i < 7; ++i) {
        rv.push_back(format_date("%a", {2024, 1, first + i}));
    }
    return rv;
}

} // namespace tiny::wm
