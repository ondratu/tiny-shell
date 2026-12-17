#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <map>
#include <string>
#include <vector>

#include "button.h"
#include "label.h"
#include "container.h"
#include "plugin/widgets.h"
#include "wm/notification_picture.h"
#include "wm/notification_store.h"
#include "wm/status_tray.h"

namespace tiny::wm {

//! The first line of a text, without the blanks around it
std::string first_line(const std::string& text);

//! A line of text of a card that its card can draw as hovered
class CardLine : public tiny::LabelButton {
  public:
    using tiny::LabelButton::LabelButton;

    void set_hover(bool over);
    bool is_hovered() const { return is_hover; }
};

/**
 * @short The cards of notifications in a container, one under another: the
 * row with the small icon and the name of the program and a cross, the summary
 * (bold) and the first line of the body with the picture at their left, and
 * the buttons of the actions (but `default`, which is the click on the card).
 * The popups and the list use it, so a notification looks the same in both.
 * `clear()` and `add()` must not be called from a click on a card.
 */
class NotificationCards {
  public:
    //! The container must outlive the cards, and be realized when they are
    //! added
    explicit NotificationCards(tiny::Container& host);
    ~NotificationCards();

    NotificationCards(const NotificationCards&) = delete;
    NotificationCards& operator=(const NotificationCards&) = delete;

    //! The card of a notification was clicked
    std::function<void(uint32_t id)> on_pick;
    //! A button of an action was pressed
    std::function<void(uint32_t id, const std::string& key)> on_action;
    //! The cross of a card was pressed
    std::function<void(uint32_t id)> on_close;
    //! The pictures of a notification in the sides that the card has; without
    //! it the cards have none
    std::function<NotificationPictures(const Notification&, int image_side,
                                       int app_side)>
            pictures;

    //! Add the card of `note` `wide` pixels wide with its top at `first`;
    //! returns its height
    int add(const Notification& note, int first, int wide);

    //! The name of the program is followed by how long ago the card came
    bool show_age = false;

    //! The name of the program is in the heading of the card; a group of
    //! cards has it once, in its own heading
    bool show_name = true;

    //! The left of the cards in the host (0 when the host has only them)
    int x_offset = 0;

    //! The most height that `add` can use for `note`: what it has with a
    //! picture, whatever the pictures are
    static int most_height_of(const Notification& note);

    //! Take all the cards away
    void clear();

    size_t size() const { return cards.size(); }

    //! The texts of the buttons of the actions of the cards
    std::vector<std::string> action_texts() const;

    //! How many parts of the card (the name, the text, the pictures) are
    //! drawn as the pointer is over them: all or none, the card is one
    //! thing; the cross and the buttons of actions are not of that
    size_t hovered_parts(size_t card) const;

    //! The parts of the card number `card` (0 is the first added), null when
    //! the card has none
    const tiny::LabelButton* header(size_t card) const;
    const tiny::LabelButton* close_button(size_t card) const;
    const tiny::LabelButton* title(size_t card) const;
    const tiny::LabelButton* body(size_t card) const;
    const tiny::LabelButton* action_button(size_t card, size_t index) const;
    const StatusIcon* image(size_t card) const;
    const StatusIcon* app_icon(size_t card) const;

  private:
    struct Card {
        uint32_t id = 0;
        std::unique_ptr<CardLine> header;
        std::unique_ptr<tiny::LabelButton> close;
        std::unique_ptr<StatusIcon> app_icon;
        std::unique_ptr<StatusIcon> image;
        std::unique_ptr<CardLine> summary;
        std::unique_ptr<CardLine> body;
        std::unique_ptr<tiny::Label> button_row; //!< behind the buttons
        std::vector<std::unique_ptr<tiny::LabelButton>> buttons;

        void set_hover(bool over) const;
        size_t hovered() const;
    };

    tiny::Container& host;
    std::vector<Card> cards;
};

/**
 * @short The popups of the notifications: a few cards at the top of the work
 * area, in its middle, the newest at the top.
 *
 * A card has a row with the small icon and the name of the program and a
 * button that closes the notification, then the summary (bold) and the first
 * line of the body, with the picture of the notification at their left, and
 * the buttons of the actions of the program (but `default`, which is the
 * click on the card). It takes no focus. `update()` makes all the cards
 * again, so it must not be called from a click on a card (the manager calls
 * it from the loop).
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

    //! The cross of a card was pressed: the user does not want the
    //! notification
    std::function<void(uint32_t id)> on_close;

    //! The pictures of a notification in the sides that the card has; without
    //! it the cards have none
    std::function<NotificationPictures(const Notification&, int image_side,
                                       int app_side)>
            pictures;

    //! Over all the windows again, when it is shown
    void raise();

    //! The numbers of the notifications that are shown, the newest first
    const std::vector<uint32_t>& shown() const { return ids; }

    //! The texts of the buttons of the actions of the cards, for the tests
    std::vector<std::string> action_texts() const;

    //! The place of the window, for the tests
    const tiny::Rect& placed() const { return placement; }

    //! How many parts of the card are drawn as the pointer is over them; see
    //! `NotificationCards`
    size_t hovered_parts(size_t card) const
    {
        return cards.hovered_parts(card);
    }

    //! The parts of the card number `card` (0 is the newest), for the tests;
    //! null when the card has none
    const tiny::LabelButton* header(size_t card) const
    {
        return cards.header(card);
    }
    const tiny::LabelButton* close_button(size_t card) const
    {
        return cards.close_button(card);
    }
    const tiny::LabelButton* title(size_t card) const
    {
        return cards.title(card);
    }
    const tiny::LabelButton* body(size_t card) const
    {
        return cards.body(card);
    }
    const tiny::LabelButton* action_button(size_t card, size_t index) const
    {
        return cards.action_button(card, index);
    }
    const StatusIcon* image(size_t card) const { return cards.image(card); }
    const StatusIcon* app_icon(size_t card) const
    {
        return cards.app_icon(card);
    }

  private:
    NotificationCards cards;
    std::vector<uint32_t> ids;
    tiny::Rect placement{0, 0, 0, 0};
};

/**
 * @short The cards of all the notifications that are put into a container (a
 * popup or the dialog): a card for each (the newest first) as the popups
 * have, as many as fit the room, and a line that dismisses all of them. A
 * click on a card picks it, the cross dismisses it.
 *
 * The container must outlive the view and be realized when `build()` is
 * called.
 */
class NotificationListView {
  public:
    //! The most of the cards in the list (the newest)
    static constexpr size_t max_cards = 12;

    //! All the notifications of `store`, the newest first; the counts of the
    //! groups are of all of them, the list shows `max_cards` of them
    static std::vector<Notification> notes_of(const NotificationStore& store);

    //! The width of the list
    static int width();

    NotificationListView(tiny::Container& host,
                         std::vector<Notification> notes);
    ~NotificationListView();

    NotificationListView(const NotificationListView&) = delete;
    NotificationListView& operator=(const NotificationListView&) = delete;

    //! Make the cards with the top left corner at `left`, `top` of the host;
    //! the cards that do not fit `room` pixels of height are left out.
    //! Returns the height that they take.
    int build(int left, int top, int room);

    //! A card was clicked
    std::function<void(uint32_t id)> on_pick;

    //! A button of an action of a card was pressed
    std::function<void(uint32_t id, const std::string& key)> on_action;

    //! The cross of a card was pressed; the list stays as it is
    std::function<void(uint32_t id)> on_close;

    //! The line "Dismiss All" was clicked
    std::function<void()> on_clear;

    //! The button "Clear" in the heading of a group was pressed; the ids of
    //! the cards of the group in the list
    std::function<void(const std::vector<uint32_t>& ids)> on_clear_group;

    //! The name of a group was pressed (the heading is a button that folds
    //! and opens it); `open` is what the group should be now. The list is not
    //! changed, the host makes it again.
    std::function<void(const std::string& key, bool open)> on_toggle_group;

    //! What the user chose for a group (by name): open or folded. A group
    //! without a choice is folded to its newest card when it has more than
    //! `fold_over` cards, and open otherwise.
    std::map<std::string, bool> group_choices;
    static constexpr size_t fold_over = 3;

    //! The pictures of the cards, as of the popups
    std::function<NotificationPictures(const Notification&, int image_side,
                                       int app_side)>
            pictures;

    //! The button with the name of the group number `group`, for the tests
    const tiny::LabelButton* group_title_button(size_t group) const;

    //! The texts of the headings of the groups ("Mail (3)"), for the tests
    std::vector<std::string> group_headings() const;

    //! The button of the group number `group` (0 is the first), for the tests;
    //! null when there is none
    const tiny::LabelButton* group_clear_button(size_t group) const;

    //! The parts of the card number `card` (0 is the newest), for the tests;
    //! null when the card has none
    const tiny::LabelButton* header(size_t card) const
    {
        return cards.header(card);
    }
    const tiny::LabelButton* close_button(size_t card) const
    {
        return cards.close_button(card);
    }
    const tiny::LabelButton* title(size_t card) const
    {
        return cards.title(card);
    }
    const tiny::LabelButton* body(size_t card) const
    {
        return cards.body(card);
    }
    const tiny::LabelButton* action_button(size_t card, size_t index) const
    {
        return cards.action_button(card, index);
    }
    const StatusIcon* image(size_t card) const { return cards.image(card); }

    //! How many cards the list has
    size_t size() const { return cards.size(); }

    //! The line that dismisses all, for the tests
    const tiny::LabelButton* clear_button() const { return clear_line.get(); }

  private:
    //! The heading of the cards of a program that has more of them
    struct Group {
        std::string key;
        std::vector<uint32_t> ids;
        std::unique_ptr<CardLine> title;
        std::unique_ptr<CardLine> clear;
    };

    void add_group_heading(const std::string& name, size_t count, bool open,
                           int left, int top, int wide);

    tiny::Container& host;
    std::vector<Notification> notes;
    NotificationCards cards;
    std::vector<Group> groups;
    std::unique_ptr<tiny::Label> footer; //!< behind the button
    std::unique_ptr<tiny::LabelButton> clear_line;
};

/**
 * @short The bell and the count of the notifications in the panel, like the
 * widgets of the plugins; a click opens the list. The bell is crossed out
 * while "Do Not Disturb" is on. It is shown only when the panel says so.
 */
class NotificationCounter : public tiny::plugin::PluginButton {
  public:
    explicit NotificationCounter(SymbolicIcons* icons = nullptr);
    ~NotificationCounter() override;

    void set_events(long mask = 0) override;

    void set_count(size_t count);

    //! The bell is crossed out while the notifications are quiet
    void set_quiet(bool quiet);

    //! The name of the icon that is shown
    const std::string& bell() const { return bell_name; }

    //! The text for `count` notifications
    static std::string text_of(size_t count);

    //! A click on the count
    std::function<void()> on_open;

  private:
    void clicked(const XEvent&) const;

    std::string bell_name;
};

} // namespace tiny::wm
