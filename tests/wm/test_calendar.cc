#include "wm_helpers.h"
#include "wm/shell_theme.h"

#include "wm/calendar.h"

using tiny::wm::CalendarDate;
using tiny::wm::CalendarView;
using tiny::wm::WeekStart;
using Strings = std::vector<std::string>;

namespace {

const CalendarDate today{2026, 12, 15};

//! A click on a button of the popup
void click(const tiny::Widget& button)
{
    send(button.get_window(),
         make_event(EnterNotify)); // a click counts only on hover
    send(button.get_window(), make_event(ButtonRelease));
}

//! The calendar in a popup that is as wide as it is
struct Shown {
    Shown(const CalendarDate& day, WeekStart start):
        host(CalendarView::width_of(day, start), 1), view(host, day, start)
    {
        host.realize(root_window());
        host.set_events();
        height = view.build(0, 0);
        host.resize(host.get_width(), height);
    }

    tiny::Popover host;
    CalendarView view;
    int height = 0;
};

class CalendarViewTest : public ::testing::Test {
  protected:
    const WidgetFont font;
    const ShellFonts shell_fonts;
};

} // namespace

TEST_F(CalendarViewTest, shows_today_and_its_month)
{
    const Shown popup(today, WeekStart::Monday);

    EXPECT_EQ(popup.view.weekday_text(), "Tuesday");
    EXPECT_EQ(popup.view.date_text(), "15 December 2026");
    EXPECT_EQ(popup.view.month_text(), "December 2026");
    EXPECT_EQ(popup.view.get_month(), (CalendarDate{2026, 12, 1}));
}

TEST_F(CalendarViewTest, has_six_weeks_of_the_days_that_the_week_starts_with)
{
    const Shown monday(today, WeekStart::Monday);
    const Shown sunday(today, WeekStart::Sunday);

    ASSERT_EQ(monday.view.day_texts().size(), 42u);
    EXPECT_EQ(monday.view.day_texts()[0], "30");
    EXPECT_EQ(monday.view.day_texts()[1], "1");
    EXPECT_EQ(monday.view.day_texts()[41], "10");
    EXPECT_EQ(sunday.view.day_texts()[0], "29");
    EXPECT_EQ(sunday.view.day_texts()[2], "1");
    ASSERT_EQ(monday.view.heading_texts().size(), 7u);
    EXPECT_EQ(sunday.view.heading_texts()[1], monday.view.heading_texts()[0]);
    EXPECT_EQ(sunday.view.heading_texts()[0], monday.view.heading_texts()[6]);
}

TEST_F(CalendarViewTest, only_the_day_of_today_is_marked)
{
    Shown popup(today, WeekStart::Monday);

    EXPECT_EQ(popup.view.today_texts(), Strings{"15"});

    popup.view.step_month(1);
    EXPECT_TRUE(popup.view.today_texts().empty());
    popup.view.step_month(-1);
    EXPECT_EQ(popup.view.today_texts(), Strings{"15"});
}

TEST_F(CalendarViewTest, the_arrows_go_to_the_previous_and_to_the_next_month)
{
    const Shown popup(today, WeekStart::Monday);
    ASSERT_NE(popup.view.previous_button(), nullptr);

    click(*popup.view.previous_button()); // the arrow on the left
    EXPECT_EQ(popup.view.month_text(), "November 2026");
    EXPECT_EQ(popup.view.get_month(), (CalendarDate{2026, 11, 1}));
    EXPECT_EQ(popup.view.date_text(), "15 December 2026"); // it is still today

    click(*popup.view.next_button()); // the arrow on the right
    click(*popup.view.next_button());
    EXPECT_EQ(popup.view.month_text(), "January 2027");
    EXPECT_EQ(popup.view.day_texts()[4], "1"); // 2027-01-01 is a Friday
}

TEST_F(CalendarViewTest, the_year_changes_with_the_month)
{
    Shown popup({2026, 1, 3}, WeekStart::Monday);

    popup.view.step_month(-1);

    EXPECT_EQ(popup.view.month_text(), "December 2025");
}

TEST_F(CalendarViewTest, has_the_same_height_in_all_the_months)
{
    Shown popup(today, WeekStart::Monday);
    const int height = popup.height;

    for (int i = 0; i < 12; ++i) {
        popup.view.step_month(1);
        EXPECT_EQ(attributes_of(popup.host).height, height);
        EXPECT_EQ(popup.view.day_texts().size(), 42u);
    }
}

TEST_F(CalendarViewTest, nothing_is_changed_before_it_is_built)
{
    tiny::Popover host(600, 400);
    tiny::wm::CalendarView view(host, today, WeekStart::Monday);

    view.step_month(2);

    EXPECT_EQ(view.get_month(), (CalendarDate{2027, 2, 1}));
    EXPECT_EQ(view.month_text(), "");
    EXPECT_TRUE(view.day_texts().empty());
}

TEST_F(CalendarViewTest, a_column_is_wide_enough_for_the_name_of_a_day)
{
    const Shown popup(today, WeekStart::Monday);
    XftFont* face = tiny::wm::shell_theme.panel_widgets.get_font();
    ASSERT_NE(face, nullptr);

    EXPECT_GE(popup.view.column_width(),
              tiny::wm::shell_theme.popup_item_height);
    for (const std::string& name : popup.view.heading_texts()) {
        XGlyphInfo extents;
        XftTextExtentsUtf8(tiny::get_display(), face,
                           reinterpret_cast<const FcChar8*>(name.c_str()),
                           static_cast<int>(name.size()), &extents);
        EXPECT_GE(popup.view.column_width(), extents.xOff) << name;
    }
    EXPECT_GE(popup.view.width(),
              7 * popup.view.column_width() +
                      2 * tiny::wm::shell_theme.menu_padding);
}

TEST_F(CalendarViewTest, the_view_fills_the_room_that_a_host_gives_it)
{
    tiny::Popover host(600, 400);
    host.realize(root_window());
    tiny::wm::CalendarView view(host, today, WeekStart::Monday);

    const int height = view.build(200, 10);

    EXPECT_GT(height, 0);
    EXPECT_EQ(view.month_text(), "December 2026");
    ASSERT_NE(view.previous_button(), nullptr);
    const XWindowAttributes at = attributes_of(*view.previous_button());
    EXPECT_GE(at.x, 200); // right of the room that is left for another view
    EXPECT_GE(at.y, 10);
    EXPECT_LE(at.x + at.width, 200 + view.width());
}
