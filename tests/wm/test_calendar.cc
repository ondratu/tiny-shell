#include "wm_helpers.h"
#include "wm/shell_theme.h"

#include "wm/calendar.h"

using tiny::wm::CalendarDate;
using tiny::wm::CalendarPopup;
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

class CalendarPopupTest : public ::testing::Test {
  protected:
    const WidgetFont font;
    const ShellFonts shell_fonts;
};

} // namespace

TEST_F(CalendarPopupTest, shows_today_and_its_month)
{
    CalendarPopup popup(today, WeekStart::Monday);
    popup.realize(root_window());

    EXPECT_EQ(popup.weekday_text(), "Tuesday");
    EXPECT_EQ(popup.date_text(), "15 December 2026");
    EXPECT_EQ(popup.month_text(), "December 2026");
    EXPECT_EQ(popup.get_month(), (CalendarDate{2026, 12, 1}));
}

TEST_F(CalendarPopupTest, has_six_weeks_of_the_days_that_the_week_starts_with)
{
    CalendarPopup monday(today, WeekStart::Monday);
    monday.realize(root_window());
    CalendarPopup sunday(today, WeekStart::Sunday);
    sunday.realize(root_window());

    ASSERT_EQ(monday.day_texts().size(), 42u);
    EXPECT_EQ(monday.day_texts()[0], "30");
    EXPECT_EQ(monday.day_texts()[1], "1");
    EXPECT_EQ(monday.day_texts()[41], "10");
    EXPECT_EQ(sunday.day_texts()[0], "29");
    EXPECT_EQ(sunday.day_texts()[2], "1");
    ASSERT_EQ(monday.heading_texts().size(), 7u);
    EXPECT_EQ(sunday.heading_texts()[1], monday.heading_texts()[0]);
    EXPECT_EQ(sunday.heading_texts()[0], monday.heading_texts()[6]);
}

TEST_F(CalendarPopupTest, only_the_day_of_today_is_marked)
{
    CalendarPopup popup(today, WeekStart::Monday);
    popup.realize(root_window());

    EXPECT_EQ(popup.today_texts(), Strings{"15"});

    popup.step_month(1);
    EXPECT_TRUE(popup.today_texts().empty());
    popup.step_month(-1);
    EXPECT_EQ(popup.today_texts(), Strings{"15"});
}

TEST_F(CalendarPopupTest, the_arrows_go_to_the_previous_and_to_the_next_month)
{
    CalendarPopup popup(today, WeekStart::Monday);
    popup.realize(root_window());
    popup.set_events();
    ASSERT_NE(popup.previous_button(), nullptr);

    click(*popup.previous_button()); // the arrow on the left
    EXPECT_EQ(popup.month_text(), "November 2026");
    EXPECT_EQ(popup.get_month(), (CalendarDate{2026, 11, 1}));
    EXPECT_EQ(popup.date_text(), "15 December 2026"); // it is still today

    click(*popup.next_button()); // the arrow on the right
    click(*popup.next_button());
    EXPECT_EQ(popup.month_text(), "January 2027");
    EXPECT_EQ(popup.day_texts()[4], "1"); // 2027-01-01 is a Friday
}

TEST_F(CalendarPopupTest, the_year_changes_with_the_month)
{
    CalendarPopup popup({2026, 1, 3}, WeekStart::Monday);
    popup.realize(root_window());

    popup.step_month(-1);

    EXPECT_EQ(popup.month_text(), "December 2025");
}

TEST_F(CalendarPopupTest, has_the_same_height_in_all_the_months)
{
    CalendarPopup popup(today, WeekStart::Monday);
    popup.realize(root_window());
    const int height = popup.get_height();

    for (int i = 0; i < 12; ++i) {
        popup.step_month(1);
        EXPECT_EQ(popup.get_height(), height);
        EXPECT_EQ(popup.day_texts().size(), 42u);
    }
}

TEST_F(CalendarPopupTest, opens_under_a_button_and_stays_on_the_screen)
{
    CalendarPopup popup(today, WeekStart::Monday);
    popup.realize(root_window());
    const int screen = XDisplayWidth(tiny::get_display(), 0);

    popup.open_under(screen + 100, 30); // right of the screen

    const XWindowAttributes at = attributes_of(popup);
    EXPECT_EQ(at.map_state, IsViewable);
    EXPECT_EQ(at.x + at.width + 2 * at.border_width, screen);
    EXPECT_GE(at.y, 0);

    popup.unmap();
    popup.open_under(-50, 30); // left of the screen
    EXPECT_EQ(attributes_of(popup).x, 0);
}

TEST_F(CalendarPopupTest, nothing_is_changed_before_it_is_realized)
{
    CalendarPopup popup(today, WeekStart::Monday);

    popup.step_month(2);

    EXPECT_EQ(popup.get_month(), (CalendarDate{2027, 2, 1}));
    EXPECT_EQ(popup.month_text(), "");
    EXPECT_TRUE(popup.day_texts().empty());
}

TEST_F(CalendarPopupTest, a_column_is_wide_enough_for_the_name_of_a_day)
{
    CalendarPopup popup(today, WeekStart::Monday);
    popup.realize(root_window());
    XftFont* face = tiny::wm::shell_theme.panel_widgets.get_font();
    ASSERT_NE(face, nullptr);

    EXPECT_GE(popup.column_width(), tiny::wm::shell_theme.popup_item_height);
    for (const std::string& name : popup.heading_texts()) {
        XGlyphInfo extents;
        XftTextExtentsUtf8(tiny::get_display(), face,
                           reinterpret_cast<const FcChar8*>(name.c_str()),
                           static_cast<int>(name.size()), &extents);
        EXPECT_GE(popup.column_width(), extents.xOff) << name;
    }
    EXPECT_GE(popup.get_width(),
              7 * popup.column_width() +
                      2 * tiny::wm::shell_theme.menu_padding);
}
