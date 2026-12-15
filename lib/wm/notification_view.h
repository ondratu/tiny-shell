#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "button.h"
#include "container.h"
#include "wm/notification_store.h"

namespace tiny::wm {

//! The first line of a text, without the blanks around it
std::string first_line(const std::string& text);

//! What the list shows of a notification: the summary and the first line of
//! the body after a dash
std::string notification_line(const Notification& note);

/**
 * @short The popups of the notifications: a few cards in the top right corner
 * of the work area, the newest at the top.
 *
 * A card has the summary, the first line of the body and the buttons of the
 * actions of the program (but `default`, which is the click on the card). It
 * takes no focus. `update()` makes all the cards again, so it must not be
 * called from a click on a card (the manager calls it from the loop).
 */
class NotificationToasts : public tiny::Container {
  public:
    static constexpr size_t max_shown = 3;

    NotificationToasts();
    ~NotificationToasts() override;

    void realize(::Window root, int x = 0, int y = 0) override;

    int get_border() const override { return 0; }

    //! Show the popups of `store` in the corner of `area` (the work area);
    //! nothing to show takes the window away. The widget must be realized.
    void update(const NotificationStore& store, const tiny::Rect& area);

    //! The notification of a card that was clicked
    std::function<void(uint32_t id)> on_pick;

    //! A button of an action was pressed
    std::function<void(uint32_t id, const std::string& key)> on_action;

    //! Over all the windows again, when it is shown
    void raise();

    //! The numbers of the notifications that are shown, the newest first
    const std::vector<uint32_t>& shown() const { return ids; }

    //! The texts of the buttons of the actions of the cards, for the tests
    std::vector<std::string> action_texts() const;

    //! The place of the window, for the tests
    const tiny::Rect& placed() const { return placement; }

  private:
    struct Card {
        uint32_t id = 0;
        std::unique_ptr<tiny::LabelButton> summary;
        std::unique_ptr<tiny::LabelButton> body;
        std::vector<std::unique_ptr<tiny::LabelButton>> buttons;
    };

    void clear();

    std::vector<Card> cards;
    std::vector<uint32_t> ids;
    tiny::Rect placement{0, 0, 0, 0};
};

/**
 * @short The list of all the notifications that a click on the count opens:
 * a line for each (the newest first), a click on it dismisses it, and a line
 * that dismisses all of them.
 */
class NotificationList : public tiny::Popover {
  public:
    static constexpr size_t max_lines = 12;

    struct Line {
        uint32_t id = 0;
        std::string text;
    };

    //! The lines of the newest notifications of `store`
    static std::vector<Line> lines_of(const NotificationStore& store);

    explicit NotificationList(std::vector<Line> lines);
    ~NotificationList() override;

    void realize(::Window parent, int x = 0, int y = 0) override;

    //! Open it under the middle of a button, within the screen
    void open_under(int middle, int top);

    //! A line was clicked
    std::function<void(uint32_t id)> on_pick;

    //! The line "Dismiss all" was clicked
    std::function<void()> on_clear;

    //! The texts of the lines, the last is the one that clears
    std::vector<std::string> texts() const;

    //! The button of the line `index`, for the tests (null when there is none)
    const tiny::LabelButton* button(size_t index) const;

  private:
    std::vector<Line> lines;
    std::vector<std::unique_ptr<tiny::LabelButton>> buttons;
};

/**
 * @short The count of the notifications in the panel; a click opens the list.
 * It is shown only when there is something in the list.
 */
class NotificationCounter : public tiny::LabelButton {
  public:
    NotificationCounter();
    ~NotificationCounter() override;

    void set_events(long mask = 0) override;

    void set_count(size_t count);

    //! The text for `count` notifications
    static std::string text_of(size_t count);

    //! The middle and the bottom of the button in the root window, from the
    //! click
    std::function<void(int middle, int bottom)> on_open;

  private:
    void clicked(const XEvent& e);
};

} // namespace tiny::wm
