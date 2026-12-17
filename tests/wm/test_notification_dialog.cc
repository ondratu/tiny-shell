#include "wm_helpers.h"
#include "wm/shell_theme.h"

#include "wm/notification_dialog.h"

using tiny::wm::CalendarDate;
using tiny::wm::Notification;
using tiny::wm::NotificationDialog;
using tiny::wm::NotificationListView;
using tiny::wm::WeekStart;

namespace {

const CalendarDate today{2026, 12, 15};

//! A click on a button
void click(const tiny::Widget& button)
{
    send(button.get_window(),
         make_event(EnterNotify)); // a click counts only on hover
    send(button.get_window(), make_event(ButtonRelease));
}

int x_of(const tiny::Widget& widget)
{
    return attributes_of(widget).x;
}

Notification note(uint32_t id, const std::string& summary)
{
    Notification n;
    n.id = id;
    n.summary = summary;
    return n;
}

class NotificationDialogTest : public ::testing::Test {
  protected:
    const WidgetFont font;
    const ShellFonts shell_fonts;
};

} // namespace

TEST_F(NotificationDialogTest, without_notifications_it_is_only_the_calendar)
{
    NotificationDialog dialog(today, WeekStart::Monday, {}, false);
    dialog.realize(root_window());

    EXPECT_EQ(dialog.list(), nullptr);
    EXPECT_EQ(dialog.calendar().month_text(), "December 2026");
    EXPECT_EQ(dialog.get_width(), dialog.calendar().width());
    EXPECT_LT(x_of(*dialog.calendar().previous_button()),
              dialog.calendar().width());
}

TEST_F(NotificationDialogTest, without_cards_the_switch_is_left_of_the_calendar)
{
    NotificationDialog dialog(today, WeekStart::Monday, {});
    dialog.realize(root_window());

    EXPECT_EQ(dialog.list(), nullptr);
    ASSERT_NE(dialog.quiet_button(), nullptr);
    EXPECT_EQ(dialog.quiet_button()->get_text(), "[ ] Do Not Disturb");
    EXPECT_EQ(dialog.get_width(),
              NotificationListView::width() + 2 + dialog.calendar().width());
    EXPECT_LT(x_of(*dialog.quiet_button()),
              x_of(*dialog.calendar().previous_button()));
}

TEST_F(NotificationDialogTest, the_switch_flips_and_the_dialog_stays)
{
    NotificationDialog dialog(today, WeekStart::Monday, {note(1, "one")});
    std::vector<bool> values;
    dialog.on_quiet = [&values](bool value) { values.push_back(value); };
    dialog.realize(root_window());
    dialog.open_under(200, 30);
    ASSERT_NE(dialog.quiet_button(), nullptr);

    click(*dialog.quiet_button());
    EXPECT_EQ(dialog.quiet_button()->get_text(), "[x] Do Not Disturb");
    click(*dialog.quiet_button());
    EXPECT_EQ(dialog.quiet_button()->get_text(), "[ ] Do Not Disturb");
    EXPECT_EQ(values, (std::vector<bool>{true, false}));
    EXPECT_EQ(attributes_of(dialog).map_state, IsViewable);
}

TEST_F(NotificationDialogTest, the_switch_is_over_the_cards)
{
    NotificationDialog dialog(today, WeekStart::Monday, {note(1, "one")});
    dialog.set_quiet(true);
    dialog.realize(root_window());

    ASSERT_NE(dialog.list(), nullptr);
    EXPECT_EQ(dialog.quiet_button()->get_text(), "[x] Do Not Disturb");
    EXPECT_LT(attributes_of(*dialog.quiet_button()).y,
              attributes_of(*dialog.list()->header(0)).y);
}

TEST_F(NotificationDialogTest, the_notifications_are_left_of_the_calendar)
{
    NotificationDialog dialog(today, WeekStart::Monday,
                              {note(2, "two"), note(1, "one")});
    dialog.realize(root_window());

    ASSERT_NE(dialog.list(), nullptr);
    ASSERT_EQ(dialog.list()->size(), 2u);
    EXPECT_EQ(x_of(*dialog.list()->header(0)), 0);
    EXPECT_GE(x_of(*dialog.calendar().previous_button()),
              NotificationListView::width());
    EXPECT_GE(dialog.get_width(),
              NotificationListView::width() + dialog.calendar().width());
    EXPECT_EQ(dialog.calendar().day_texts().size(), 42u);
}

TEST_F(NotificationDialogTest, it_is_as_high_as_the_higher_of_the_two)
{
    NotificationDialog calendar_only(today, WeekStart::Monday, {});
    calendar_only.realize(root_window());
    std::vector<Notification> many;
    for (uint32_t i = 1; i <= 8; ++i) {
        many.push_back(note(i, "n" + std::to_string(i)));
    }
    NotificationDialog tall(today, WeekStart::Monday, many);
    tall.realize(root_window());

    EXPECT_GT(tall.get_height(), calendar_only.get_height());
    EXPECT_GE(tall.get_height(),
              attributes_of(*tall.list()->clear_button()).y +
                      attributes_of(*tall.list()->clear_button()).height);
}

TEST_F(NotificationDialogTest, a_card_that_does_not_fit_the_room_is_left_out)
{
    std::vector<Notification> many;
    for (uint32_t i = 1; i <= 8; ++i) {
        many.push_back(note(i, "n" + std::to_string(i)));
    }
    NotificationDialog dialog(today, WeekStart::Monday, many);
    dialog.set_room(4 * tiny::wm::shell_theme.popup_item_height);
    dialog.realize(root_window());

    ASSERT_NE(dialog.list(), nullptr);
    EXPECT_LT(dialog.list()->size(), 8u);
    EXPECT_GE(dialog.list()->size(), 1u);
}

TEST_F(NotificationDialogTest, a_pick_an_action_or_the_clear_line_close_it)
{
    uint32_t picked = 0;
    std::string action;
    bool cleared = false;
    NotificationDialog dialog(today, WeekStart::Monday, {note(7, "seven")});
    dialog.on_pick = [&](uint32_t id) { picked = id; };
    dialog.on_action = [&](uint32_t id, const std::string& key) {
        picked = id;
        action = key;
    };
    dialog.on_clear = [&] { cleared = true; };
    dialog.realize(root_window());

    dialog.open_under(300, 30);
    click(*dialog.list()->header(0));
    EXPECT_EQ(picked, 7u);
    EXPECT_EQ(attributes_of(dialog).map_state, IsUnmapped);

    dialog.open_under(300, 30);
    click(*dialog.list()->clear_button());
    EXPECT_TRUE(cleared);
    EXPECT_EQ(attributes_of(dialog).map_state, IsUnmapped);
}

TEST_F(NotificationDialogTest, the_cross_of_a_card_keeps_it_open)
{
    uint32_t closed = 0;
    NotificationDialog dialog(today, WeekStart::Monday, {note(7, "seven")});
    dialog.on_close = [&](uint32_t id) { closed = id; };
    dialog.realize(root_window());
    dialog.open_under(300, 30);

    click(*dialog.list()->close_button(0));

    EXPECT_EQ(closed, 7u);
    EXPECT_EQ(attributes_of(dialog).map_state, IsViewable);
}

TEST_F(NotificationDialogTest, the_clear_of_a_group_keeps_it_open)
{
    std::vector<uint32_t> closed;
    Notification one = note(7, "seven");
    one.app_name = "Mail";
    Notification two = note(8, "eight");
    two.app_name = "Mail";
    NotificationDialog dialog(today, WeekStart::Monday, {one, two});
    dialog.on_clear_group = [&](const std::vector<uint32_t>& ids) {
        closed = ids;
    };
    dialog.realize(root_window());
    dialog.open_under(300, 30);

    click(*dialog.list()->group_clear_button(0));

    EXPECT_EQ(closed, (std::vector<uint32_t>{7, 8}));
    EXPECT_EQ(attributes_of(dialog).map_state, IsViewable);
}

TEST_F(NotificationDialogTest, the_heading_of_a_group_keeps_it_open)
{
    std::string toggled;
    bool opened = true;
    Notification one = note(7, "seven");
    one.app_name = "Mail";
    Notification two = note(8, "eight");
    two.app_name = "Mail";
    NotificationDialog dialog(today, WeekStart::Monday, {one, two});
    dialog.on_toggle_group = [&](const std::string& key, bool open) {
        toggled = key;
        opened = open;
    };
    dialog.set_group_choices({{"Mail", false}});
    dialog.realize(root_window());
    dialog.open_under(300, 30);
    // folded by the choice: two cards are one
    EXPECT_EQ(dialog.list()->size(), 1u);

    click(*dialog.list()->group_title_button(0));

    EXPECT_EQ(toggled, "Mail");
    EXPECT_TRUE(opened); // it is folded, so it should be opened
    EXPECT_EQ(attributes_of(dialog).map_state, IsViewable);
}

TEST_F(NotificationDialogTest, it_opens_under_a_button_and_stays_on_the_screen)
{
    NotificationDialog dialog(today, WeekStart::Monday, {note(1, "one")});
    dialog.realize(root_window());
    const int screen = XDisplayWidth(tiny::get_display(), 0);

    dialog.open_under(screen + 100, 30);

    const XWindowAttributes at = attributes_of(dialog);
    EXPECT_EQ(at.map_state, IsViewable);
    EXPECT_EQ(at.x + at.width + 2 * at.border_width, screen);
    dialog.unmap();
    dialog.open_under(-50, 30);
    EXPECT_EQ(attributes_of(dialog).x, 0);
}
