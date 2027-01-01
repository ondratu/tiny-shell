#include "wm_helpers.h"

#include "wm/notification_view.h"

using tiny::wm::Notification;
using tiny::wm::NotificationAction;
using tiny::wm::NotificationCounter;
using tiny::wm::NotificationListView;
using tiny::wm::NotificationStore;
using tiny::wm::NotificationToasts;
using Strings = std::vector<std::string>;

namespace {

//! The size of a font in pixels; the height of its line can differ between the
//! weights of one size
double pixel_size(const XftFont* font)
{
    double size = 0;
    EXPECT_EQ(FcPatternGetDouble(font->pattern, FC_PIXEL_SIZE, 0, &size),
              FcResultMatch);
    return size;
}

//! A click on a button
void click(const tiny::Widget& button)
{
    send(button.get_window(),
         make_event(EnterNotify)); // a click counts only on hover
    send(button.get_window(), make_event(ButtonRelease));
}

//! A click on a picture of a card
void click_icon(const tiny::wm::StatusIcon& icon)
{
    send(icon.get_window(), make_event(EnterNotify));
    XEvent press = make_event(ButtonPress);
    press.xbutton.button = Button1;
    send(icon.get_window(), press);
    XEvent release = make_event(ButtonRelease);
    release.xbutton.button = Button1;
    send(icon.get_window(), release);
}

//! The left edge of a widget in its parent
int x_of(const tiny::Widget& widget)
{
    XWindowAttributes attrs;
    XGetWindowAttributes(tiny::get_display(), widget.get_window(), &attrs);
    return attrs.x;
}

//! The top edge and the height of a widget in its parent
std::pair<int, int> span_of(const tiny::Widget& widget)
{
    XWindowAttributes attrs;
    XGetWindowAttributes(tiny::get_display(), widget.get_window(), &attrs);
    return {attrs.y, attrs.height};
}

Notification note(const std::string& summary, const std::string& body = "",
                  std::vector<NotificationAction> actions = {})
{
    Notification n;
    n.sender = ":1.1";
    n.summary = summary;
    n.body = body;
    n.actions = std::move(actions);
    return n;
}

Notification note_of(const std::string& app, const std::string& summary)
{
    Notification n = note(summary);
    n.app_name = app;
    return n;
}

//! The list in a popup as wide as it is
struct ListInPopup {
    explicit ListInPopup(std::vector<Notification> notes):
        host(NotificationListView::width(), 1), view(host, std::move(notes))
    {}

    //! Returns the height of the list
    int show(int room = 1000)
    {
        host.realize(root_window());
        host.set_events();
        return view.build(0, 0, room);
    }

    tiny::Popover host;
    NotificationListView view;
};

class NotificationViewTest : public ::testing::Test {
  protected:
    const WidgetFont font;
    const ShellFonts shell_fonts;
    NotificationStore store;
    const tiny::Rect area{0, 30, 1000, 700};
};

} // namespace

TEST(NotificationText, the_first_line_is_trimmed)
{
    EXPECT_EQ(tiny::wm::first_line("  one  \ntwo"), "one");
    EXPECT_EQ(tiny::wm::first_line("\ntwo"), "");
    EXPECT_EQ(tiny::wm::first_line("   "), "");
    EXPECT_EQ(tiny::wm::first_line(""), "");
}

TEST_F(NotificationViewTest, the_popups_are_cards_in_the_middle_under_the_panel)
{
    NotificationToasts toasts;
    toasts.realize(root_window());
    store.add(note("first"));
    store.add(note("second", "text"));
    toasts.update(store, area);

    ASSERT_EQ(toasts.shown().size(), 2u);
    EXPECT_EQ(toasts.shown()[0], store.entries()[1].notification.id); // newest
    EXPECT_TRUE(toasts.get_maped());
    const tiny::Rect at = toasts.placed();
    EXPECT_GT(at.width, 0);
    EXPECT_GT(at.height, 0);
    EXPECT_GE(at.y, area.y);
    EXPECT_LE(at.x + at.width, area.x + area.width);
    // in the middle of the work area, not at its side
    EXPECT_LE(std::abs((at.x + at.width / 2) - (area.x + area.width / 2)), 1);
}

TEST_F(NotificationViewTest, only_a_few_cards_are_shown_and_only_popups)
{
    NotificationToasts toasts;
    toasts.realize(root_window());
    Notification brief = note("gone");
    brief.timeout = std::chrono::milliseconds(1000);
    const auto gone = store.add(brief);
    store.expire(NotificationStore::Clock::now() + std::chrono::hours(1));
    EXPECT_FALSE(store.find(gone)->popup);
    // an expired one stays out of the cards
    Notification forever = note("forever");
    forever.timeout = std::chrono::milliseconds(0);
    for (size_t i = 0; i < 6; ++i) {
        store.add(forever);
    }
    toasts.update(store, area);
    EXPECT_EQ(toasts.shown().size(), NotificationToasts::max_shown);
    for (const uint32_t id : toasts.shown()) {
        EXPECT_NE(id, gone);
    }
}

TEST_F(NotificationViewTest, nothing_to_show_takes_the_window_away)
{
    NotificationToasts toasts;
    toasts.realize(root_window());
    const uint32_t id = store.add(note("a"));
    toasts.update(store, area);
    EXPECT_TRUE(toasts.get_maped());
    store.close(id, tiny::wm::CloseReason::Dismissed);
    toasts.update(store, area);
    EXPECT_FALSE(toasts.get_maped());
    EXPECT_TRUE(toasts.shown().empty());
}

TEST_F(NotificationViewTest, an_update_that_is_not_realized_is_an_error)
{
    NotificationToasts toasts;
    store.add(note("a"));
    testing::internal::CaptureStderr();
    toasts.update(store, area);
    EXPECT_NE(testing::internal::GetCapturedStderr().find("realized"),
              std::string::npos);
    EXPECT_TRUE(toasts.shown().empty());
}

TEST_F(NotificationViewTest, the_cards_are_made_again_at_every_update)
{
    NotificationToasts toasts;
    toasts.realize(root_window());
    for (int i = 0; i < 50; ++i) {
        store.add(note("n" + std::to_string(i), "b"));
        toasts.update(store, area);
    }
    EXPECT_EQ(toasts.shown().size(), NotificationToasts::max_shown);
}

TEST_F(NotificationViewTest, the_buttons_are_the_actions_but_default)
{
    NotificationToasts toasts;
    toasts.realize(root_window());
    store.add(note("a", "b",
                   {{"default", "Open"}, {"reply", "Reply"}, {"mute", ""}}));
    toasts.update(store, area);
    EXPECT_EQ(toasts.action_texts(), (Strings{"Reply", "mute"}));
}

TEST_F(NotificationViewTest, a_click_on_a_card_and_on_a_button_is_told)
{
    NotificationToasts toasts;
    toasts.realize(root_window());
    toasts.set_events();
    const uint32_t id = store.add(note("a", "b", {{"reply", "Reply"}}));
    toasts.update(store, area);

    std::vector<uint32_t> picked;
    std::vector<std::string> actions;
    toasts.on_pick = [&](uint32_t n) { picked.push_back(n); };
    toasts.on_action = [&](uint32_t n, const std::string& key) {
        EXPECT_EQ(n, id);
        actions.push_back(key);
    };
    click(*toasts.title(0));
    click(*toasts.body(0));
    click(*toasts.header(0));
    click(*toasts.action_button(0, 0));
    EXPECT_EQ(picked, (std::vector<uint32_t>{id, id, id}));
    EXPECT_EQ(actions, (Strings{"reply"}));
}

TEST_F(NotificationViewTest, a_card_names_the_program_and_can_be_closed)
{
    NotificationToasts toasts;
    toasts.realize(root_window());
    toasts.set_events();
    Notification n = note("Subject", "Text");
    n.app_name = "Mail";
    const uint32_t id = store.add(n);
    toasts.update(store, area);

    ASSERT_NE(toasts.header(0), nullptr);
    EXPECT_EQ(toasts.header(0)->get_text(), "Mail");
    ASSERT_NE(toasts.close_button(0), nullptr);
    EXPECT_EQ(toasts.close_button(0)->get_text(), "\xC3\x97");

    std::vector<uint32_t> picked;
    std::vector<uint32_t> closed;
    toasts.on_pick = [&](uint32_t got) { picked.push_back(got); };
    toasts.on_close = [&](uint32_t got) { closed.push_back(got); };
    click(*toasts.close_button(0));
    // the cross is no click on the card
    EXPECT_EQ(closed, (std::vector<uint32_t>{id}));
    EXPECT_TRUE(picked.empty());
}

TEST_F(NotificationViewTest, a_card_without_a_name_can_still_be_closed)
{
    NotificationToasts toasts;
    toasts.realize(root_window());
    store.add(note("Subject"));
    toasts.update(store, area);
    EXPECT_EQ(toasts.header(0)->get_text(), "");
    EXPECT_NE(toasts.close_button(0), nullptr);
}

TEST_F(NotificationViewTest, the_summary_is_bold_and_the_text_is_not)
{
    NotificationToasts toasts;
    toasts.realize(root_window());
    store.add(note("Subject", "Text"));
    toasts.update(store, area);
    EXPECT_EQ(&toasts.title(0)->get_style(),
              &tiny::wm::shell_theme.panel_title);
    EXPECT_EQ(&toasts.body(0)->get_style(),
              &tiny::wm::shell_theme.panel_widgets);
    // the same size of the font, only the weight is not
    EXPECT_DOUBLE_EQ(
            pixel_size(tiny::wm::shell_theme.panel_title.get_font()),
            pixel_size(tiny::wm::shell_theme.panel_widgets.get_font()));
}

TEST_F(NotificationViewTest, the_pictures_are_asked_for_and_shown)
{
    NotificationToasts toasts;
    toasts.realize(root_window());
    toasts.set_events();
    int image_side = 0;
    int app_side = 0;
    toasts.pictures = [&](const Notification&, int image, int app) {
        image_side = image;
        app_side = app;
        tiny::wm::NotificationPictures rv;
        rv.image = tiny::image::Image{1, 1, {0xFFFF0000}};
        rv.app = tiny::image::Image{1, 1, {0xFF00FF00}};
        return rv;
    };
    const uint32_t id = store.add(note("Subject", "Text"));
    toasts.update(store, area);

    EXPECT_GT(image_side, app_side);
    EXPECT_GT(app_side, 0);
    ASSERT_NE(toasts.image(0), nullptr);
    EXPECT_TRUE(toasts.image(0)->has_picture());
    ASSERT_NE(toasts.app_icon(0), nullptr);
    EXPECT_TRUE(toasts.app_icon(0)->has_picture());
    // the text is next to the picture, not under it
    EXPECT_GT(x_of(*toasts.title(0)), x_of(*toasts.image(0)));
    EXPECT_EQ(x_of(*toasts.title(0)), x_of(*toasts.body(0)));

    // a click on a picture is a click on the card
    std::vector<uint32_t> picked;
    toasts.on_pick = [&](uint32_t n) { picked.push_back(n); };
    click_icon(*toasts.image(0));
    click_icon(*toasts.app_icon(0));
    EXPECT_EQ(picked, (std::vector<uint32_t>{id, id}));
}

TEST_F(NotificationViewTest, a_card_without_pictures_has_the_text_at_the_edge)
{
    NotificationToasts toasts;
    toasts.realize(root_window());
    store.add(note("Subject", "Text"));
    toasts.update(store, area);
    EXPECT_EQ(toasts.image(0), nullptr);
    EXPECT_EQ(toasts.app_icon(0), nullptr);
    EXPECT_EQ(x_of(*toasts.title(0)), 0);

    // pictures that are nothing are no pictures
    toasts.pictures = [](const Notification&, int, int) {
        return tiny::wm::NotificationPictures{};
    };
    toasts.update(store, area);
    EXPECT_EQ(toasts.image(0), nullptr);
    EXPECT_EQ(x_of(*toasts.title(0)), 0);
}

TEST_F(NotificationViewTest, the_pointer_over_a_part_lights_the_whole_card)
{
    NotificationToasts toasts;
    toasts.realize(root_window());
    toasts.set_events();
    toasts.pictures = [](const Notification&, int, int) {
        tiny::wm::NotificationPictures rv;
        rv.image = tiny::image::Image{1, 1, {0xFFFF0000}};
        rv.app = tiny::image::Image{1, 1, {0xFF00FF00}};
        return rv;
    };
    store.add(note("Subject", "Text", {{"reply", "Reply"}}));
    Notification other = note("Other");
    store.add(other);
    toasts.update(store, area);
    ASSERT_EQ(toasts.shown().size(), 2u);
    EXPECT_EQ(toasts.hovered_parts(0), 0u);

    // the card of "Other" is the first: the header, the title and the picture
    send(toasts.title(0)->get_window(), make_event(EnterNotify));
    const size_t all = toasts.hovered_parts(0);
    EXPECT_GE(all, 4u);
    EXPECT_EQ(toasts.hovered_parts(1), 0u);
    send(toasts.title(0)->get_window(), make_event(LeaveNotify));
    EXPECT_EQ(toasts.hovered_parts(0), 0u);

    // the picture lights the text, too
    send(toasts.image(1)->get_window(), make_event(EnterNotify));
    EXPECT_GT(toasts.hovered_parts(1), 4u);
    send(toasts.image(1)->get_window(), make_event(LeaveNotify));
    EXPECT_EQ(toasts.hovered_parts(1), 0u);

    // the cross and a button are lit alone
    send(toasts.close_button(1)->get_window(), make_event(EnterNotify));
    send(toasts.action_button(1, 0)->get_window(), make_event(EnterNotify));
    EXPECT_EQ(toasts.hovered_parts(1), 0u);
}

TEST_F(NotificationViewTest, the_parts_fill_the_card_without_a_gap)
{
    NotificationToasts toasts;
    toasts.realize(root_window());
    toasts.pictures = [](const Notification&, int, int) {
        tiny::wm::NotificationPictures rv;
        rv.image = tiny::image::Image{1, 1, {0xFFFF0000}};
        return rv;
    };
    // the picture is taller than the text of one line and of two
    store.add(note("Only a summary"));
    store.add(note("Summary", "and a text"));
    toasts.update(store, area);
    ASSERT_EQ(toasts.shown().size(), 2u);

    // with a text: the summary and the text are the height of the picture
    const auto [title_top, title_height] = span_of(*toasts.title(0));
    const auto [body_top, body_height] = span_of(*toasts.body(0));
    const auto [image_top, image_height] = span_of(*toasts.image(0));
    EXPECT_EQ(title_top, image_top);
    EXPECT_EQ(body_top, title_top + title_height);
    EXPECT_EQ(title_height + body_height, image_height);

    // without it the summary alone is
    const auto [alone_top, alone_height] = span_of(*toasts.title(1));
    const auto [picture_top, picture_height] = span_of(*toasts.image(1));
    EXPECT_EQ(alone_top, picture_top);
    EXPECT_EQ(alone_height, picture_height);
}

TEST_F(NotificationViewTest, the_parts_of_a_card_that_is_not_there_are_null)
{
    NotificationToasts toasts;
    toasts.realize(root_window());
    store.add(note("Subject"));
    toasts.update(store, area);
    EXPECT_EQ(toasts.body(0), nullptr);
    EXPECT_EQ(toasts.title(1), nullptr);
    EXPECT_EQ(toasts.action_button(0, 0), nullptr);
}

TEST_F(NotificationViewTest, the_list_has_the_newest_first_and_a_limit)
{
    for (size_t i = 0; i < NotificationListView::max_cards + 5; ++i) {
        store.add(note("n" + std::to_string(i)));
    }
    const auto notes = NotificationListView::notes_of(store);
    ASSERT_EQ(notes.size(), NotificationListView::max_cards + 5);
    EXPECT_EQ(notes[0].summary,
              "n" + std::to_string(NotificationListView::max_cards + 4));
    EXPECT_EQ(notes[0].id, store.entries().back().notification.id);
    ListInPopup popup(notes);
    popup.show();
    EXPECT_EQ(popup.view.size(), NotificationListView::max_cards);
    EXPECT_EQ(popup.view.title(0)->get_text(),
              "n" + std::to_string(NotificationListView::max_cards + 4));
}

TEST_F(NotificationViewTest, a_group_counts_all_its_notifications_not_the_shown)
{
    const size_t many = NotificationListView::max_cards + 8;
    for (size_t i = 0; i < many; ++i) {
        store.add(note_of("Mail", "m" + std::to_string(i)));
    }
    ListInPopup popup(NotificationListView::notes_of(store));
    popup.view.group_choices = {{"Mail", true}}; // open, so the limit works
    popup.show();
    EXPECT_EQ(popup.view.size(), NotificationListView::max_cards);
    EXPECT_EQ(popup.view.group_headings(),
              (Strings{"- Mail (" + std::to_string(many) + ")"}));
    size_t cleared = 0;
    popup.view.on_clear_group = [&](const std::vector<uint32_t>& got) {
        cleared = got.size();
    };
    click(*popup.view.group_clear_button(0));
    EXPECT_EQ(cleared, many); // also the ones that are not shown
}

TEST_F(NotificationViewTest, the_list_has_the_same_cards_as_the_popups)
{
    Notification mail = note("Subject", "Text");
    mail.app_name = "Mail";
    store.add(mail);
    ListInPopup popup(NotificationListView::notes_of(store));
    NotificationListView& list = popup.view;
    popup.show();
    ASSERT_NE(list.header(0), nullptr);
    EXPECT_EQ(list.header(0)->get_text(), "Mail");
    ASSERT_NE(list.close_button(0), nullptr);
    ASSERT_NE(list.title(0), nullptr);
    EXPECT_EQ(list.title(0)->get_text(), "Subject");
    EXPECT_EQ(&list.title(0)->get_style(), &tiny::wm::shell_theme.panel_title);
    ASSERT_NE(list.body(0), nullptr);
    EXPECT_EQ(list.body(0)->get_text(), "Text");
    EXPECT_EQ(list.header(1), nullptr);
}

TEST_F(NotificationViewTest, the_list_says_how_long_ago_a_card_came)
{
    Notification mail = note("Subject");
    mail.app_name = "Mail";
    mail.received = std::chrono::system_clock::now() - std::chrono::hours(3);
    store.add(mail);
    ListInPopup popup(NotificationListView::notes_of(store));
    NotificationListView& list = popup.view;
    popup.show();
    ASSERT_NE(list.header(0), nullptr);
    EXPECT_EQ(list.header(0)->get_text(), "Mail \xC2\xB7 3 h ago");
}

TEST_F(NotificationViewTest, a_card_without_a_program_name_has_only_the_age)
{
    Notification anonymous = note("Subject");
    anonymous.received =
            std::chrono::system_clock::now() - std::chrono::minutes(5);
    store.add(anonymous);
    ListInPopup popup(NotificationListView::notes_of(store));
    NotificationListView& list = popup.view;
    popup.show();
    ASSERT_NE(list.header(0), nullptr);
    EXPECT_EQ(list.header(0)->get_text(), "5 min ago");
}

TEST_F(NotificationViewTest, the_popups_do_not_say_how_long_ago)
{
    Notification mail = note("Subject");
    mail.app_name = "Mail";
    mail.received = std::chrono::system_clock::now() - std::chrono::hours(3);
    store.add(mail);
    NotificationToasts toasts;
    toasts.realize(root_window());
    toasts.update(store, area);
    ASSERT_NE(toasts.header(0), nullptr);
    EXPECT_EQ(toasts.header(0)->get_text(), "Mail");
}

TEST_F(NotificationViewTest, the_list_shows_the_pictures_of_its_cards)
{
    store.add(note("Subject"));
    ListInPopup popup(NotificationListView::notes_of(store));
    NotificationListView& list = popup.view;
    int asked = 0;
    list.pictures = [&](const Notification&, int, int) {
        ++asked;
        tiny::wm::NotificationPictures pictures;
        pictures.image = tiny::image::Image{1, 1, {0xFFFF0000}};
        return pictures;
    };
    popup.show();
    EXPECT_EQ(asked, 1);
    EXPECT_NE(list.image(0), nullptr);
}

TEST_F(NotificationViewTest, a_click_in_the_list_picks_a_card_or_closes_it)
{
    store.add(note("one"));
    const uint32_t two = store.add(note("two", "text"));
    ListInPopup popup(NotificationListView::notes_of(store));
    NotificationListView& list = popup.view;
    popup.show();

    std::vector<uint32_t> picked;
    std::vector<uint32_t> closed;
    list.on_pick = [&](uint32_t id) { picked.push_back(id); };
    list.on_close = [&](uint32_t id) { closed.push_back(id); };
    click(*list.close_button(0));
    EXPECT_EQ(closed, (std::vector<uint32_t>{two}));
    EXPECT_TRUE(picked.empty());
    click(*list.title(0));
    EXPECT_EQ(picked, (std::vector<uint32_t>{two}));
}

TEST_F(NotificationViewTest, a_button_of_a_card_in_the_list_presses_its_action)
{
    const uint32_t id = store.add(note("one", "", {{"reply", "Reply"}}));
    ListInPopup popup(NotificationListView::notes_of(store));
    NotificationListView& list = popup.view;
    popup.show();
    std::vector<std::string> pressed;
    list.on_action = [&](uint32_t got_id, const std::string& key) {
        EXPECT_EQ(got_id, id);
        pressed.push_back(key);
    };
    ASSERT_NE(list.action_button(0, 0), nullptr);
    click(*list.action_button(0, 0));
    EXPECT_EQ(pressed, (Strings{"reply"}));
}

TEST_F(NotificationViewTest, the_list_has_a_line_that_dismisses_all)
{
    store.add(note("one"));
    ListInPopup popup(NotificationListView::notes_of(store));
    NotificationListView& list = popup.view;
    popup.show();
    int cleared = 0;
    list.on_clear = [&] { ++cleared; };
    ASSERT_NE(list.clear_button(), nullptr);
    EXPECT_EQ(list.clear_button()->get_text(), "Dismiss All");
    click(*list.clear_button());
    EXPECT_EQ(cleared, 1);
}

TEST_F(NotificationViewTest, the_list_puts_the_cards_of_a_program_together)
{
    store.add(note_of("Mail", "m1"));
    store.add(note_of("Chat", "c1"));
    store.add(note_of("Mail", "m2"));
    // the newest first: m2, c1, m1; Mail has the newest, so it goes first
    ListInPopup popup(NotificationListView::notes_of(store));
    NotificationListView& list = popup.view;
    popup.show();
    ASSERT_EQ(list.size(), 3u);
    EXPECT_EQ(list.title(0)->get_text(), "m2");
    EXPECT_EQ(list.title(1)->get_text(), "m1");
    EXPECT_EQ(list.title(2)->get_text(), "c1");
}

TEST_F(NotificationViewTest, a_group_of_two_or_more_has_a_heading_with_a_count)
{
    store.add(note_of("Mail", "m1"));
    store.add(note_of("Chat", "c1"));
    store.add(note_of("Mail", "m2"));
    ListInPopup popup(NotificationListView::notes_of(store));
    NotificationListView& list = popup.view;
    popup.show();
    // Chat is alone, it has no heading
    EXPECT_EQ(list.group_headings(), (Strings{"- Mail (2)"}));
    ASSERT_NE(list.group_clear_button(0), nullptr);
    EXPECT_EQ(list.group_clear_button(0)->get_text(), "Clear");
    EXPECT_EQ(list.group_clear_button(1), nullptr);
    // the name is in the heading, the cards of the group have only the age
    EXPECT_EQ(list.header(0)->get_text(), "");
    EXPECT_EQ(list.header(2)->get_text(), "Chat");
}

TEST_F(NotificationViewTest, the_clear_button_of_a_group_closes_its_cards)
{
    const uint32_t first = store.add(note_of("Mail", "m1"));
    store.add(note_of("Chat", "c1"));
    const uint32_t second = store.add(note_of("Mail", "m2"));
    ListInPopup popup(NotificationListView::notes_of(store));
    NotificationListView& list = popup.view;
    popup.show();
    std::vector<std::vector<uint32_t>> cleared;
    list.on_clear_group = [&](const std::vector<uint32_t>& ids) {
        cleared.push_back(ids);
    };
    click(*list.group_clear_button(0));
    ASSERT_EQ(cleared.size(), 1u);
    EXPECT_EQ(cleared[0], (std::vector<uint32_t>{second, first}));
}

TEST_F(NotificationViewTest, notifications_without_a_name_are_not_grouped)
{
    store.add(note("one"));
    store.add(note("two"));
    ListInPopup popup(NotificationListView::notes_of(store));
    popup.show();
    EXPECT_TRUE(popup.view.group_headings().empty());
    EXPECT_EQ(popup.view.size(), 2u);
}

TEST_F(NotificationViewTest, a_program_known_by_its_desktop_file_is_grouped)
{
    Notification one = note("one");
    one.desktop_entry = "mail";
    Notification two = note("two");
    two.desktop_entry = "mail";
    store.add(one);
    store.add(two);
    ListInPopup popup(NotificationListView::notes_of(store));
    popup.show();
    EXPECT_EQ(popup.view.group_headings(), (Strings{"- mail (2)"}));
}

//! `count` cards of Mail and one of Chat, the newest is the Chat
void add_mails(NotificationStore& store, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        store.add(note_of("Mail", "m" + std::to_string(i)));
    }
    store.add(note_of("Chat", "c"));
}

TEST_F(NotificationViewTest, a_group_of_three_is_open)
{
    add_mails(store, 3);
    ListInPopup popup(NotificationListView::notes_of(store));
    popup.show();
    EXPECT_EQ(popup.view.size(), 4u);
    EXPECT_EQ(popup.view.group_headings(), (Strings{"- Mail (3)"}));
}

TEST_F(NotificationViewTest, a_group_of_more_than_three_is_folded_to_the_last)
{
    add_mails(store, 4);
    ListInPopup popup(NotificationListView::notes_of(store));
    popup.show();
    // the Chat, and the newest card of Mail (m3)
    ASSERT_EQ(popup.view.size(), 2u);
    EXPECT_EQ(popup.view.title(1)->get_text(), "m3");
    EXPECT_EQ(popup.view.group_headings(), (Strings{"+ Mail (4)"}));
}

TEST_F(NotificationViewTest, the_heading_of_a_group_folds_and_opens_it)
{
    add_mails(store, 4);
    ListInPopup popup(NotificationListView::notes_of(store));
    popup.show();
    std::vector<std::pair<std::string, bool>> toggled;
    popup.view.on_toggle_group = [&](const std::string& key, bool open) {
        toggled.emplace_back(key, open);
    };
    ASSERT_NE(popup.view.group_title_button(0), nullptr);
    click(*popup.view.group_title_button(0));
    // it is folded, so it should be opened
    ASSERT_EQ(toggled.size(), 1u);
    EXPECT_EQ(toggled[0], std::make_pair(std::string("Mail"), true));
}

TEST_F(NotificationViewTest, the_choice_of_the_user_wins_over_the_count)
{
    add_mails(store, 4);
    ListInPopup open(NotificationListView::notes_of(store));
    open.view.group_choices = {{"Mail", true}};
    open.show();
    EXPECT_EQ(open.view.size(), 5u);
    EXPECT_EQ(open.view.group_headings(), (Strings{"- Mail (4)"}));

    NotificationStore few;
    add_mails(few, 2);
    ListInPopup folded(NotificationListView::notes_of(few));
    folded.view.group_choices = {{"Mail", false}};
    folded.show();
    EXPECT_EQ(folded.view.size(), 2u);
    EXPECT_EQ(folded.view.group_headings(), (Strings{"+ Mail (2)"}));
}

TEST_F(NotificationViewTest, the_clear_of_a_folded_group_closes_all_its_cards)
{
    add_mails(store, 4);
    ListInPopup popup(NotificationListView::notes_of(store));
    popup.show();
    size_t closed = 0;
    popup.view.on_clear_group = [&](const std::vector<uint32_t>& ids) {
        closed = ids.size();
    };
    click(*popup.view.group_clear_button(0));
    EXPECT_EQ(closed, 4u);
}

TEST_F(NotificationViewTest, a_heading_takes_room_a_card_that_does_not_fit_goes)
{
    for (size_t i = 0; i < 4; ++i) {
        store.add(note_of("Mail", "m" + std::to_string(i)));
    }
    const int one =
            tiny::wm::NotificationCards::most_height_of(note("n", "text"));
    ListInPopup popup(NotificationListView::notes_of(store));
    popup.view.group_choices = {{"Mail", true}}; // four are folded, open them
    const int height = popup.show(2 * one);
    EXPECT_LE(height, 2 * one);
    EXPECT_GE(popup.view.size(), 1u);
    EXPECT_LT(popup.view.size(), 4u);
}

TEST_F(NotificationViewTest, the_list_has_only_the_cards_that_fit_the_room)
{
    for (size_t i = 0; i < 6; ++i) {
        store.add(note("n" + std::to_string(i), "text"));
    }
    const int one =
            tiny::wm::NotificationCards::most_height_of(note("n", "text"));
    ListInPopup popup(NotificationListView::notes_of(store));
    NotificationListView& list = popup.view;
    const int height = popup.show(3 * one);
    EXPECT_GE(list.size(), 1u);
    EXPECT_LT(list.size(), 4u);
    EXPECT_LE(height, 3 * one);
}

TEST_F(NotificationViewTest, the_list_has_the_first_card_even_without_room)
{
    store.add(note("one", "text"));
    store.add(note("two", "text"));
    ListInPopup popup(NotificationListView::notes_of(store));
    NotificationListView& list = popup.view;
    popup.show(1);
    EXPECT_EQ(list.size(), 1u);
}

TEST_F(NotificationViewTest, a_long_line_is_shortened_to_the_list)
{
    store.add(note(std::string(1000, 'x')));
    ListInPopup popup(NotificationListView::notes_of(store));
    NotificationListView& list = popup.view;
    popup.show();
    EXPECT_LT(list.title(0)->get_text().size(), 200u);
}

TEST_F(NotificationViewTest, a_button_of_an_action_is_not_as_wide_as_the_card)
{
    store.add(note("one", "text", {{"reply", "Reply"}, {"mute", "Mute"}}));
    NotificationToasts toasts;
    toasts.realize(root_window());
    toasts.update(store, area);

    const tiny::LabelButton* reply = toasts.action_button(0, 0);
    const tiny::LabelButton* mute = toasts.action_button(0, 1);
    ASSERT_NE(reply, nullptr);
    ASSERT_NE(mute, nullptr);
    const int wide = toasts.placed().width;
    EXPECT_LT(attributes_of(*reply).width, wide / 2);
    EXPECT_LT(x_of(*reply), x_of(*mute)); // in the order, not overlapping
    EXPECT_LE(x_of(*reply) + attributes_of(*reply).width, x_of(*mute));
    // at the right edge of the card
    EXPECT_LE(wide - (x_of(*mute) + attributes_of(*mute).width),
              tiny::wm::shell_theme.menu_padding);
}

TEST_F(NotificationViewTest, the_counter_shows_the_number)
{
    EXPECT_EQ(NotificationCounter::text_of(3), "3");
    EXPECT_EQ(NotificationCounter::text_of(99), "99");
    EXPECT_EQ(NotificationCounter::text_of(100), "99+");
    EXPECT_EQ(NotificationCounter::text_of(100000), "99+");

    NotificationCounter counter;
    counter.set_count(7);
    EXPECT_EQ(counter.get_text(), "7");
}

TEST_F(NotificationViewTest, the_counter_keeps_its_width_for_any_number)
{
    NotificationCounter counter;
    counter.realize(root_window(), 0, 0);
    counter.set_count(7);
    const int one = counter.get_width();
    counter.set_count(100);

    EXPECT_EQ(counter.get_width(), one);
}

TEST_F(NotificationViewTest, the_bell_is_crossed_out_in_do_not_disturb)
{
    NotificationCounter counter;
    EXPECT_EQ(counter.bell(), "preferences-system-notifications");
    counter.set_quiet(true);
    EXPECT_EQ(counter.bell(), "notifications-disabled");
    counter.set_quiet(false);
    EXPECT_EQ(counter.bell(), "preferences-system-notifications");
}

TEST_F(NotificationViewTest, both_bells_are_icons_of_the_shell)
{
    const tiny::wm::SymbolicIcons icons(tiny::get_display(), root_window(),
                                        {"data"});
    NotificationCounter counter;
    EXPECT_FALSE(icons.find(counter.bell()).empty());
    counter.set_quiet(true);
    EXPECT_FALSE(icons.find(counter.bell()).empty());
}

TEST_F(NotificationViewTest, a_click_on_the_counter_asks_for_the_list)
{
    NotificationCounter counter;
    counter.realize(root_window(), 0, 0);
    counter.set_events();
    int opened = 0;
    counter.on_open = [&] { ++opened; };
    click(counter);
    EXPECT_EQ(opened, 1);
}

TEST_F(NotificationViewTest, the_list_view_puts_the_cards_where_the_host_says)
{
    store.add(note("one"));
    store.add(note("two"));
    tiny::Popover host(900, 600);
    host.realize(root_window());
    NotificationListView view(host, NotificationListView::notes_of(store));

    const int height = view.build(300, 20, 580);

    ASSERT_EQ(view.size(), 2u);
    EXPECT_GT(height, 0);
    EXPECT_EQ(x_of(*view.header(0)), 300);
    EXPECT_GE(span_of(*view.header(0)).first, 20);
    // the button is in the middle of the list, not over the whole row
    EXPECT_GT(x_of(*view.clear_button()), 300);
    EXPECT_LT(attributes_of(*view.clear_button()).width,
              NotificationListView::width());
    EXPECT_LE(std::abs((x_of(*view.clear_button()) +
                        attributes_of(*view.clear_button()).width / 2) -
                       (300 + NotificationListView::width() / 2)),
              1);
    EXPECT_LE(x_of(*view.close_button(0)), 300 + NotificationListView::width());
}

TEST_F(NotificationViewTest,
       the_list_view_leaves_out_what_does_not_fit_the_room)
{
    for (int i = 0; i < 6; ++i) {
        store.add(note("n" + std::to_string(i)));
    }
    tiny::Popover host(900, 900);
    host.realize(root_window());
    NotificationListView view(host, NotificationListView::notes_of(store));

    view.build(0, 0, 3 * tiny::wm::shell_theme.popup_item_height * 2);

    EXPECT_LT(view.size(), 6u);
    EXPECT_GE(view.size(), 1u);
}
