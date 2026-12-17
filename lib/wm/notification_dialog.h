#pragma once

#include <functional>
#include <memory>
#include <map>
#include <string>
#include <vector>

#include "container.h"
#include "label.h"
#include "wm/calendar.h"
#include "wm/notification_view.h"

namespace tiny::wm {

/**
 * @short The dialog under the clock: the notifications at the left, with the
 * switch of "Do not disturb" over them, and the calendar at the right.
 *
 * It is made again at every opening, so it shows the day that it is and the
 * notifications that are there. A pick, an action or the line that dismisses
 * all closes it; the cross of a card does not.
 */
class NotificationDialog : public tiny::Popover {
  public:
    /**
     * With `with_notifications` the notifications are at the left even when
     * there are none (the switch of "Do not disturb" is there); without it
     * the dialog is only the calendar.
     */
    NotificationDialog(const CalendarDate& today, WeekStart start,
                       std::vector<Notification> notes,
                       bool with_notifications = true);

    ~NotificationDialog() override;

    void realize(::Window parent, int x = 0, int y = 0) override;

    //! Also tells that it was closed
    void unmap() override;

    //! The dialog was closed (by a click outside, a pick or the shell)
    std::function<void()> on_closed;

    //! Open it under the middle of a button, within the screen
    void open_under(int middle, int top);

    //! The height of the room for the notifications (the cards that do not
    //! fit are left out); before `realize`. The default is the screen.
    void set_room(int room_height) { room = room_height; }

    //! A card was clicked
    std::function<void(uint32_t id)> on_pick;

    //! A button of an action of a card was pressed
    std::function<void(uint32_t id, const std::string& key)> on_action;

    //! The cross of a card was pressed; the dialog stays as it is
    std::function<void(uint32_t id)> on_close;

    //! The line "Dismiss All" was clicked
    std::function<void()> on_clear;

    //! The button "Clear" of a group of cards was pressed; the dialog stays as
    //! it is
    std::function<void(const std::vector<uint32_t>& ids)> on_clear_group;

    //! The name of a group was pressed; the dialog stays as it is
    std::function<void(const std::string& key, bool open)> on_toggle_group;

    //! What the user chose for the groups, see `NotificationListView`; before
    //! `realize`
    void set_group_choices(const std::map<std::string, bool>& choices)
    {
        if (list_view) {
            list_view->group_choices = choices;
        }
    }

    //! Whether "Do not disturb" is on, as the switch shows it; before
    //! `realize`
    void set_quiet(bool value) { quiet = value; }

    //! The switch of "Do not disturb" was pressed; `value` is what it is now.
    //! The dialog stays as it is.
    std::function<void(bool value)> on_quiet;

    //! The switch, for the tests; null without the notifications
    const tiny::LabelButton* quiet_button() const { return quiet_switch.get(); }

    //! The pictures of the cards, as of the popups
    std::function<NotificationPictures(const Notification&, int image_side,
                                       int app_side)>
            pictures;

    CalendarView& calendar() { return calendar_view; }
    const CalendarView& calendar() const { return calendar_view; }

    //! The notifications; null when there are none
    const NotificationListView* list() const { return list_view.get(); }

  private:
    CalendarView calendar_view;
    std::unique_ptr<NotificationListView> list_view;
    std::unique_ptr<tiny::LabelButton> quiet_switch;
    bool with_column;
    bool quiet = false;
    //! The color of the dialog behind the calendar and under the cards
    std::unique_ptr<tiny::Label> calendar_ground;
    std::unique_ptr<tiny::Label> list_ground;
    int room = 0;
};

} // namespace tiny::wm
