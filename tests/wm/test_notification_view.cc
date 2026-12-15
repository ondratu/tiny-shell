#include "wm_helpers.h"

#include "wm/notification_view.h"

using tiny::wm::Notification;
using tiny::wm::NotificationAction;
using tiny::wm::NotificationCounter;
using tiny::wm::NotificationList;
using tiny::wm::NotificationStore;
using tiny::wm::NotificationToasts;
using Strings = std::vector<std::string>;

namespace {

//! A click on a button
void click(const tiny::Widget& button)
{
    send(button.get_window(),
         make_event(EnterNotify)); // a click counts only on hover
    send(button.get_window(), make_event(ButtonRelease));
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

TEST(NotificationText, a_line_has_the_summary_and_the_start_of_the_body)
{
    EXPECT_EQ(tiny::wm::notification_line(note("Mail", "2 new\nmore")),
              "Mail \xE2\x80\x94 2 new");
    EXPECT_EQ(tiny::wm::notification_line(note("Mail")), "Mail");
    EXPECT_EQ(tiny::wm::notification_line(note("", "only body")), "only body");
    Notification nothing = note("");
    nothing.app_name = "app";
    EXPECT_EQ(tiny::wm::notification_line(nothing), "app");
}

TEST_F(NotificationViewTest, the_popups_are_cards_in_the_top_right_corner)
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
    EXPECT_GT(at.x, area.width / 2);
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
    // the first window below the container is the summary of the card
    ::Window root;
    ::Window parent;
    ::Window* kids = nullptr;
    unsigned int count = 0;
    XQueryTree(tiny::get_display(), toasts.get_window(), &root, &parent, &kids,
               &count);
    ASSERT_EQ(count, 3u); // the summary, the body, the button
    send(kids[0], make_event(EnterNotify));
    send(kids[0], make_event(ButtonRelease));
    send(kids[2], make_event(EnterNotify));
    send(kids[2], make_event(ButtonRelease));
    XFree(kids);
    EXPECT_EQ(picked, (std::vector<uint32_t>{id}));
    EXPECT_EQ(actions, (Strings{"reply"}));
}

TEST_F(NotificationViewTest, the_list_has_the_newest_first_and_a_limit)
{
    for (size_t i = 0; i < NotificationList::max_lines + 5; ++i) {
        store.add(note("n" + std::to_string(i)));
    }
    const auto lines = NotificationList::lines_of(store);
    ASSERT_EQ(lines.size(), NotificationList::max_lines);
    EXPECT_EQ(lines[0].text,
              "n" + std::to_string(NotificationList::max_lines + 4));
    EXPECT_EQ(lines[0].id, store.entries().back().notification.id);
}

TEST_F(NotificationViewTest, a_click_in_the_list_dismisses_one_or_all)
{
    store.add(note("one"));
    const uint32_t two = store.add(note("two", "text"));
    NotificationList list(NotificationList::lines_of(store));
    list.realize(root_window());
    list.set_events();
    EXPECT_EQ(list.texts(),
              (Strings{"two \xE2\x80\x94 text", "one", "Dismiss all"}));

    std::vector<uint32_t> picked;
    int cleared = 0;
    list.on_pick = [&](uint32_t id) { picked.push_back(id); };
    list.on_clear = [&] { ++cleared; };
    click(*list.button(0));
    EXPECT_EQ(picked, (std::vector<uint32_t>{two}));
    EXPECT_EQ(cleared, 0);
    EXPECT_FALSE(list.get_maped());
    click(*list.button(2));
    EXPECT_EQ(cleared, 1);
    EXPECT_EQ(list.button(3), nullptr);
}

TEST_F(NotificationViewTest, a_long_line_is_shortened_to_the_list)
{
    store.add(note(std::string(1000, 'x')));
    NotificationList list(NotificationList::lines_of(store));
    list.realize(root_window());
    EXPECT_LT(list.texts()[0].size(), 200u);
}

TEST_F(NotificationViewTest, the_counter_shows_the_number)
{
    EXPECT_EQ(NotificationCounter::text_of(3), "\xE2\x97\x8F 3");
    EXPECT_EQ(NotificationCounter::text_of(99), "\xE2\x97\x8F 99");
    EXPECT_EQ(NotificationCounter::text_of(100), "\xE2\x97\x8F 99+");
    EXPECT_EQ(NotificationCounter::text_of(100000), "\xE2\x97\x8F 99+");

    NotificationCounter counter;
    counter.set_count(7);
    EXPECT_EQ(counter.get_text(), "\xE2\x97\x8F 7");
}

TEST_F(NotificationViewTest, a_click_on_the_counter_asks_for_the_list)
{
    NotificationCounter counter;
    counter.realize(root_window(), 0, 0);
    counter.set_events();
    int opened = 0;
    counter.on_open = [&](int, int) { ++opened; };
    click(counter);
    EXPECT_EQ(opened, 1);
}
