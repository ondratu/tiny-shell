#pragma once

#include <memory>
#include <string>
#include <vector>

#include "button.h"
#include "container.h"
#include "label.h"
#include "wm/calendar_month.h"

namespace tiny::wm {

//! A day in the grid of the calendar: today is marked, the days of the
//! neighbor months are dimmed
class DayLabel : public tiny::Label {
  public:
    DayLabel(int width, int height);

    ~DayLabel() override;

    void mark(bool today, bool dimmed);

  protected:
    //! Today is white on the color of the accent, the others as a label
    void on_expose(const XEvent& e, void* data) override;
};

/**
 * @short The calendar: the name of today and its date, the month with the
 * arrows that go to the previous and to the next one, and the days in the
 * columns of the week (it starts with `start`). The day of today is marked.
 *
 * The widgets are put into a container (a popup or a dialog) that must
 * outlive the view and be realized when `build()` is called. It opens at the
 * month of `today`.
 */
class CalendarView {
  public:
    CalendarView(tiny::Container& host, const CalendarDate& today,
                 WeekStart start);

    ~CalendarView();

    CalendarView(const CalendarView&) = delete;
    CalendarView& operator=(const CalendarView&) = delete;

    //! The width that the calendar needs, with the padding at both sides
    int width() const { return width_of(today, start); }

    static int width_of(const CalendarDate& today, WeekStart start);

    //! Make the widgets with the top left corner at `left`, `top` of the
    //! host; returns the height that they take
    int build(int left, int top);

    //! The month that is shown (the day is 1)
    const CalendarDate& get_month() const { return shown; }

    //! Go `delta` months from the shown one (-1 the previous, 1 the next)
    void step_month(int delta);

    //! The width of a column of the days
    int column_width() const;

    //! The arrows, for the tests (null before `build`)
    const tiny::LabelButton* previous_button() const { return previous.get(); }
    const tiny::LabelButton* next_button() const { return next.get(); }

    //! The texts of the labels, for the tests: the name and the date of
    //! today, the month, the names of the days and the 42 days
    std::string weekday_text() const;
    std::string date_text() const;
    std::string month_text() const;
    std::vector<std::string> heading_texts() const;
    std::vector<std::string> day_texts() const;

    //! The days that are marked as today (a dimmed day never is)
    std::vector<std::string> today_texts() const;

  private:
    void fill_grid();

    tiny::Container& host;
    CalendarDate today;
    CalendarDate shown;
    WeekStart start;
    std::unique_ptr<tiny::Label> weekday;
    std::unique_ptr<tiny::Label> date;
    std::unique_ptr<tiny::LabelButton> previous;
    std::unique_ptr<tiny::LabelButton> next;
    std::unique_ptr<tiny::Label> month;
    std::vector<std::unique_ptr<tiny::Label>> headings;
    std::vector<std::unique_ptr<DayLabel>> days;
    std::vector<bool> is_today;
};

} // namespace tiny::wm
