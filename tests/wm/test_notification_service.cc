#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include "fake_bus.h"
#include "wm/notification_service.h"

using std::chrono::milliseconds;
using tiny::dbus::Message;
using tiny::dbus::Value;
using tiny::wm::CloseReason;
using tiny::wm::NotificationService;
using tiny::wm::NotificationStore;
using tiny::wm::Urgency;
using Clock = NotificationStore::Clock;

namespace {

constexpr const char* path = "/org/freedesktop/Notifications";
constexpr const char* interface = "org.freedesktop.Notifications";

class NotificationServiceTest : public ::testing::Test {
  protected:
    void SetUp() override
    {
        service = std::make_unique<NotificationService>(daemon.connect(timers),
                                                        timers, "1.2.3");
        service->now = [this] { return clock; };
        daemon.pump();
    }

    //! The arguments of `Notify` that a program sends, with what a test changes
    static std::vector<Value>
    args(const std::string& summary = "Hello", const std::string& body = "",
         uint32_t replaces = 0, int32_t timeout = -1,
         std::vector<std::pair<std::string, Value>> hints = {},
         const std::vector<std::string>& actions = {})
    {
        return {Value::string("app"),
                Value::uint32(replaces),
                Value::string("dialog-information"),
                Value::string(summary),
                Value::string(body),
                Value::strings(actions),
                Value::dictionary(std::move(hints)),
                Value::int32(timeout)};
    }

    //! The number of the notification, 0 when `Notify` fails
    uint32_t notify(std::vector<Value> arguments,
                    const std::string& sender = ":1.20")
    {
        const auto reply = daemon.call(sender, path, interface, "Notify",
                                       std::move(arguments));
        daemon.pump();
        if (!reply || reply->type != Message::Type::Return) {
            return 0;
        }
        return static_cast<uint32_t>(reply->arg(0).as_uint());
    }

    uint32_t notify(const std::string& summary = "Hello",
                    const std::string& sender = ":1.20")
    {
        return notify(args(summary), sender);
    }

    std::string error_of(const char* member, std::vector<Value> arguments = {},
                         const char* of = interface)
    {
        const auto reply =
                daemon.call(":1.20", path, of, member, std::move(arguments));
        return reply ? reply->error_name : std::string("no reply");
    }

    const NotificationStore::Entry* entry(uint32_t id) const
    {
        return service->store().find(id);
    }

    //! The signals of `member` that were sent
    std::vector<Message> signals(const char* member) const
    {
        return daemon.sent_of(member);
    }

    tiny::Timers timers;
    FakeDaemon daemon;
    std::unique_ptr<NotificationService> service;
    Clock::time_point clock = Clock::now();
};

} // namespace

TEST_F(NotificationServiceTest, the_name_is_asked_for_and_given_back)
{
    ASSERT_EQ(daemon.sent_of("RequestName").size(), 1u);
    EXPECT_EQ(daemon.sent_of("RequestName")[0].arg(0).as_string(), interface);
    service.reset();
    EXPECT_EQ(daemon.sent_of("ReleaseName").size(), 1u);
}

TEST_F(NotificationServiceTest, a_name_that_is_taken_is_reported)
{
    service.reset();
    FakeDaemon other;
    other.taken.insert(interface);
    testing::internal::CaptureStderr();
    const NotificationService refused(other.connect(timers), timers, "1");
    other.pump();
    EXPECT_NE(testing::internal::GetCapturedStderr().find(interface),
              std::string::npos);
}

TEST_F(NotificationServiceTest, a_notification_is_shown_and_counted)
{
    const uint32_t id = notify(args("Mail", "You have <b>2</b> new messages"));
    ASSERT_NE(id, 0u);
    ASSERT_NE(entry(id), nullptr);
    const auto& note = entry(id)->notification;
    EXPECT_EQ(note.summary, "Mail");
    EXPECT_EQ(note.body, "You have 2 new messages");
    EXPECT_EQ(note.app_name, "app");
    EXPECT_EQ(note.icon, "dialog-information");
    EXPECT_EQ(note.sender, ":1.20");
    EXPECT_EQ(note.urgency, Urgency::Normal);
    EXPECT_EQ(note.timeout, milliseconds(5000));
    EXPECT_FALSE(note.transient);
    EXPECT_EQ(service->store().count(), 1u);
}

TEST_F(NotificationServiceTest, the_numbers_differ_and_a_replacement_keeps_one)
{
    const uint32_t a = notify("a");
    const uint32_t b = notify("b");
    EXPECT_NE(a, b);
    EXPECT_EQ(notify(args("c", "", a)), a);
    EXPECT_EQ(entry(a)->notification.summary, "c");
    EXPECT_EQ(service->store().count(), 2u);
    // not of another program
    EXPECT_NE(notify(args("d", "", a), ":1.21"), a);
    EXPECT_EQ(entry(a)->notification.summary, "c");
}

TEST_F(NotificationServiceTest, hints_and_the_time_are_understood)
{
    const uint32_t low =
            notify(args("l", "", 0, 0, {{"urgency", Value::byte(0)}}));
    EXPECT_EQ(entry(low)->notification.urgency, Urgency::Low);
    EXPECT_EQ(entry(low)->notification.timeout, milliseconds(0));

    // a critical one has no time
    const uint32_t critical =
            notify(args("c", "", 0, 3000, {{"urgency", Value::byte(2)}}));
    EXPECT_EQ(entry(critical)->notification.urgency, Urgency::Critical);
    EXPECT_EQ(entry(critical)->notification.timeout, milliseconds(0));

    const uint32_t transient = notify(
            args("t", "", 0, 2500, {{"transient", Value::boolean(true)}}));
    EXPECT_TRUE(entry(transient)->notification.transient);
    EXPECT_EQ(entry(transient)->notification.timeout, milliseconds(2500));
}

TEST_F(NotificationServiceTest, the_time_of_arrival_is_kept)
{
    const auto before = std::chrono::system_clock::now();
    const uint32_t id = notify(args("m", "", 0, -1));
    const auto after = std::chrono::system_clock::now();
    EXPECT_GE(entry(id)->notification.received, before);
    EXPECT_LE(entry(id)->notification.received, after);
}

TEST_F(NotificationServiceTest, the_desktop_file_of_the_program_is_kept)
{
    const uint32_t id = notify(
            args("m", "", 0, -1,
                 {{"desktop-entry", Value::string("org.mozilla.firefox")}}));
    EXPECT_EQ(entry(id)->notification.desktop_entry, "org.mozilla.firefox");
    // a name with the suffix, a path or a bad text is no file of a menu
    const uint32_t suffix =
            notify(args("m", "", 0, -1,
                        {{"desktop-entry", Value::string("firefox.desktop")}}));
    EXPECT_EQ(entry(suffix)->notification.desktop_entry, "firefox");
    const uint32_t with_slash = notify(args(
            "m", "", 0, -1, {{"desktop-entry", Value::string("/etc/passwd")}}));
    EXPECT_EQ(entry(with_slash)->notification.desktop_entry, "");
    const uint32_t wrong =
            notify(args("m", "", 0, -1, {{"desktop-entry", Value::int32(3)}}));
    EXPECT_EQ(entry(wrong)->notification.desktop_entry, "");
}

namespace {

//! The hint `image-data`: `(iiibiiay)`
Value image_data(int width, int height, int rowstride, bool alpha, int bits,
                 int channels, const std::string& data)
{
    return Value::structure({Value::int32(width), Value::int32(height),
                             Value::int32(rowstride), Value::boolean(alpha),
                             Value::int32(bits), Value::int32(channels),
                             Value::bytes(data)});
}

} // namespace

TEST_F(NotificationServiceTest, the_picture_of_the_program_is_kept)
{
    const uint32_t id = notify(
            args("p", "", 0, -1,
                 {{"image-data",
                   image_data(2, 1, 6, false, 8, 3,
                              std::string("\xFF\x00\x00\x00\xFF\x00", 6))}}));
    ASSERT_NE(id, 0u);
    const auto& picture = entry(id)->notification.image;
    ASSERT_TRUE(picture.valid());
    EXPECT_EQ(picture.width, 2);
    EXPECT_EQ(picture.at(0, 0), 0xFFFF0000u);
    EXPECT_EQ(picture.at(1, 0), 0xFF00FF00u);
}

TEST_F(NotificationServiceTest, a_bad_picture_does_not_stop_the_notification)
{
    // the data are shorter than the size says
    const uint32_t short_data = notify(args(
            "p", "", 0, -1,
            {{"image-data", image_data(100, 100, 400, true, 8, 4, "abc")}}));
    ASSERT_NE(short_data, 0u);
    EXPECT_FALSE(entry(short_data)->notification.image.valid());
    // the picture that is too big is not read
    const uint32_t big =
            notify(args("p", "", 0, -1,
                        {{"image-data", image_data(129, 1, 516, true, 8, 4,
                                                   std::string(516, 'a'))}}));
    ASSERT_NE(big, 0u);
    EXPECT_FALSE(entry(big)->notification.image.valid());
    // not a structure of the right members
    const uint32_t wrong = notify(
            args("p", "", 0, -1,
                 {{"image-data", Value::structure({Value::string("x")})}}));
    ASSERT_NE(wrong, 0u);
    EXPECT_FALSE(entry(wrong)->notification.image.valid());
}

TEST_F(NotificationServiceTest, a_file_of_a_picture_is_never_read)
{
    // `image-path` could name any file of the user
    const uint32_t id =
            notify(args("p", "", 0, -1,
                        {{"image-path", Value::string("/etc/passwd")},
                         {"image_path", Value::string("/etc/passwd")}}));
    ASSERT_NE(id, 0u);
    EXPECT_FALSE(entry(id)->notification.image.valid());
    EXPECT_EQ(entry(id)->notification.icon, "dialog-information");
}

TEST_F(NotificationServiceTest, hints_of_a_wrong_type_are_ignored)
{
    const uint32_t id =
            notify(args("x", "", 0, -1,
                        {{"urgency", Value::string("critical")},
                         {"transient", Value::string("yes")},
                         {"image-data", Value::structure({Value::int32(1)})},
                         {"sound-file", Value::int32(7)}}));
    ASSERT_NE(id, 0u);
    EXPECT_EQ(entry(id)->notification.urgency, Urgency::Normal);
    EXPECT_FALSE(entry(id)->notification.transient);
    // urgency 9 is not a number of the specification
    const uint32_t odd =
            notify(args("y", "", 0, -1, {{"urgency", Value::byte(9)}}));
    EXPECT_EQ(entry(odd)->notification.urgency, Urgency::Normal);
    // an urgency in another integer type is read
    const uint32_t wide =
            notify(args("z", "", 0, -1, {{"urgency", Value::uint32(2)}}));
    EXPECT_EQ(entry(wide)->notification.urgency, Urgency::Critical);
}

TEST_F(NotificationServiceTest, actions_come_in_pairs_and_there_are_few)
{
    const uint32_t id = notify(args(
            "a", "", 0, -1, {},
            {"default", "Open", "reply", "Reply", "", "no key", "broken"}));
    ASSERT_NE(id, 0u);
    const auto& actions = entry(id)->notification.actions;
    ASSERT_EQ(actions.size(), 2u);
    EXPECT_EQ(actions[0].key, "default");
    EXPECT_EQ(actions[0].label, "Open");
    EXPECT_EQ(actions[1].key, "reply");

    std::vector<std::string> many;
    for (int i = 0; i < 1000; ++i) {
        many.push_back("k" + std::to_string(i));
        many.emplace_back("label");
    }
    const uint32_t big = notify(args("b", "", 0, -1, {}, many));
    EXPECT_EQ(entry(big)->notification.actions.size(),
              tiny::wm::notification_limit::actions);
}

TEST_F(NotificationServiceTest, what_is_sent_is_cut_and_made_safe)
{
    const std::string huge(200000, 'x');
    const uint32_t id = notify(
            {Value::string(huge), Value::uint32(0), Value::string(huge),
             Value::string("sum\nmary\x1b[0m"), Value::string(huge),
             Value::strings({}), Value::dictionary({}), Value::int32(-1)});
    ASSERT_NE(id, 0u);
    const auto& note = entry(id)->notification;
    EXPECT_EQ(note.app_name.size(), tiny::wm::notification_limit::app_name);
    EXPECT_EQ(note.icon.size(), tiny::wm::notification_limit::icon);
    EXPECT_EQ(note.body.size(), tiny::wm::notification_limit::body);
    EXPECT_EQ(note.summary, "sum mary[0m");
}

TEST_F(NotificationServiceTest, a_notify_of_wrong_types_is_an_error)
{
    EXPECT_EQ(error_of("Notify"), tiny::dbus::error::invalid_args);
    for (size_t wrong = 0; wrong < 8; ++wrong) {
        auto arguments = args();
        arguments[wrong] = Value::boolean(true);
        EXPECT_EQ(error_of("Notify", arguments),
                  tiny::dbus::error::invalid_args)
                << "argument " << wrong;
    }
    auto numbers = args();
    numbers[5] = Value::array("u", {Value::uint32(1)});
    EXPECT_EQ(error_of("Notify", numbers), tiny::dbus::error::invalid_args);
    auto plain = args();
    plain[6] = Value::array("s", {});
    EXPECT_EQ(error_of("Notify", plain), tiny::dbus::error::invalid_args);
    auto time = args();
    time[7] = Value::uint32(5); // a time is `i`
    EXPECT_EQ(error_of("Notify", time), tiny::dbus::error::invalid_args);
    EXPECT_EQ(service->store().count(), 0u);
}

TEST_F(NotificationServiceTest, a_call_without_a_sender_is_refused)
{
    EXPECT_EQ(notify(args(), ""), 0u);
    EXPECT_EQ(service->store().count(), 0u);
}

TEST_F(NotificationServiceTest, an_empty_notification_does_not_break_anything)
{
    EXPECT_NE(notify(args("", "")), 0u);
}

TEST_F(NotificationServiceTest, a_program_that_floods_loses_only_its_oldest)
{
    const uint32_t other = notify("other", ":1.21");
    for (int i = 0; i < 1000; ++i) {
        ASSERT_NE(notify("spam " + std::to_string(i)), 0u);
    }
    EXPECT_NE(entry(other), nullptr);
    EXPECT_EQ(service->store().count(), NotificationStore::max_per_sender + 1);
    // the program is told which ones are gone: the reason is "undefined"
    const auto closed = signals("NotificationClosed");
    ASSERT_FALSE(closed.empty());
    EXPECT_EQ(closed[0].arg(1).as_uint(), 4u);
}

TEST_F(NotificationServiceTest, a_program_closes_its_notification)
{
    const uint32_t id = notify("a");
    const auto reply = daemon.call(":1.20", path, interface,
                                   "CloseNotification", {Value::uint32(id)});
    if (!reply) {
        FAIL() << "no reply";
    }
    EXPECT_EQ(reply->type, Message::Type::Return);
    EXPECT_EQ(entry(id), nullptr);

    const auto closed = signals("NotificationClosed");
    ASSERT_EQ(closed.size(), 1u);
    EXPECT_EQ(closed[0].type, Message::Type::Signal);
    EXPECT_EQ(closed[0].destination, ":1.20"); // only that program is told
    EXPECT_EQ(closed[0].path, path);
    EXPECT_EQ(closed[0].interface, interface);
    EXPECT_EQ(closed[0].arg(0).as_uint(), id);
    EXPECT_EQ(closed[0].arg(1).as_uint(), 3u);
}

TEST_F(NotificationServiceTest, nobody_closes_what_is_not_theirs)
{
    const uint32_t id = notify("a");
    const auto theirs = daemon.call(":1.99", path, interface,
                                    "CloseNotification", {Value::uint32(id)});
    if (!theirs) {
        FAIL() << "no reply";
    }
    EXPECT_EQ(theirs->error_name, tiny::dbus::error::invalid_args);
    EXPECT_EQ(error_of("CloseNotification", {Value::uint32(id + 100)}),
              tiny::dbus::error::invalid_args);
    EXPECT_EQ(error_of("CloseNotification", {Value::string("1")}),
              tiny::dbus::error::invalid_args);
    EXPECT_EQ(error_of("CloseNotification"), tiny::dbus::error::invalid_args);
    EXPECT_NE(entry(id), nullptr);
    EXPECT_TRUE(signals("NotificationClosed").empty());
}

TEST_F(NotificationServiceTest,
       a_popup_ends_with_its_time_and_the_program_is_not_told)
{
    const uint32_t id = notify(args("a", "", 0, 3000));
    EXPECT_FALSE(timers.empty());
    EXPECT_EQ(timers.run_due(Clock::now()), 0); // not yet

    clock += milliseconds(3000);
    EXPECT_EQ(timers.run_due(Clock::now() + std::chrono::seconds(4)), 1);
    daemon.pump();
    ASSERT_NE(entry(id), nullptr); // still in the list
    EXPECT_FALSE(entry(id)->popup);
    // for the program it is open: the user may click it after an hour
    EXPECT_TRUE(signals("NotificationClosed").empty());
    EXPECT_TRUE(timers.empty()); // nothing else to wait for
}

TEST_F(NotificationServiceTest,
       a_transient_notification_expires_for_the_program)
{
    const uint32_t id = notify(
            args("a", "", 0, 3000, {{"transient", Value::boolean(true)}}));
    clock += milliseconds(3000);
    timers.run_due(Clock::now() + std::chrono::seconds(4));
    daemon.pump();
    EXPECT_EQ(entry(id), nullptr);
    const auto closed = signals("NotificationClosed");
    ASSERT_EQ(closed.size(), 1u);
    EXPECT_EQ(closed[0].arg(1).as_uint(), 1u);
}

TEST_F(NotificationServiceTest, a_timer_that_is_early_waits_again)
{
    notify(args("a", "", 0, 3000));
    // the timer runs, but the clock of the popups is not there yet
    timers.run_due(Clock::now() + std::chrono::seconds(4));
    EXPECT_FALSE(timers.empty());
    EXPECT_TRUE(signals("NotificationClosed").empty());
}

TEST_F(NotificationServiceTest, a_popup_without_a_time_sets_no_timer)
{
    notify(args("a", "", 0, 0));
    EXPECT_TRUE(timers.empty());
}

TEST_F(NotificationServiceTest, a_button_tells_the_program_and_closes)
{
    const uint32_t id = notify(
            args("a", "", 0, -1, {}, {"default", "Open", "reply", "Reply"}));
    EXPECT_FALSE(service->invoke(id, "nonsense", {}));
    EXPECT_FALSE(service->invoke(id + 1, "reply", {}));
    EXPECT_NE(entry(id), nullptr);
    EXPECT_TRUE(signals("ActionInvoked").empty());

    EXPECT_TRUE(service->invoke(id, "reply", {}));
    const auto invoked = signals("ActionInvoked");
    ASSERT_EQ(invoked.size(), 1u);
    EXPECT_EQ(invoked[0].destination, ":1.20");
    EXPECT_EQ(invoked[0].arg(0).as_uint(), id);
    EXPECT_EQ(invoked[0].arg(1).as_string(), "reply");
    const auto closed = signals("NotificationClosed");
    ASSERT_EQ(closed.size(), 1u);
    EXPECT_EQ(closed[0].arg(1).as_uint(), 2u);
    EXPECT_EQ(entry(id), nullptr);
}

TEST_F(NotificationServiceTest, the_click_on_a_popup_is_the_default_action)
{
    const uint32_t id = notify("a"); // it did not ask for any action
    EXPECT_TRUE(service->invoke(id, "default", {}));
    EXPECT_EQ(signals("ActionInvoked").size(), 1u);
}

TEST_F(NotificationServiceTest, a_button_works_after_the_popup_is_gone)
{
    const uint32_t id = notify(args("a", "", 0, 1000, {}, {"reply", "Reply"}));
    clock += milliseconds(1000);
    timers.run_due(Clock::now() + std::chrono::seconds(2));
    ASSERT_NE(entry(id), nullptr);
    ASSERT_FALSE(entry(id)->popup);
    EXPECT_TRUE(service->invoke(id, "reply", {}));
    const auto invoked = signals("ActionInvoked");
    ASSERT_EQ(invoked.size(), 1u);
    EXPECT_EQ(invoked[0].arg(1).as_string(), "reply");
    EXPECT_EQ(entry(id), nullptr);
}

TEST_F(NotificationServiceTest, the_program_gets_the_token_before_the_action)
{
    const uint32_t id = notify("a");
    ASSERT_TRUE(service->invoke(id, "default", "shell-1_TIME42"));
    const auto tokens = signals("ActivationToken");
    ASSERT_EQ(tokens.size(), 1u);
    EXPECT_EQ(tokens[0].destination, ":1.20");
    EXPECT_EQ(tokens[0].arg(0).as_uint(), id);
    EXPECT_EQ(tokens[0].arg(1).as_string(), "shell-1_TIME42");
    // the order of the sent signals: the token first
    std::vector<std::string> order;
    for (const Message& sent : daemon.sent) {
        if (sent.type == Message::Type::Signal &&
            (sent.member == "ActivationToken" ||
             sent.member == "ActionInvoked")) {
            order.push_back(sent.member);
        }
    }
    EXPECT_EQ(order,
              (std::vector<std::string>{"ActivationToken", "ActionInvoked"}));
}

TEST_F(NotificationServiceTest, the_program_closes_what_is_only_in_the_list)
{
    const uint32_t id = notify(args("a", "", 0, 1000));
    clock += milliseconds(1000);
    timers.run_due(Clock::now() + std::chrono::seconds(2));
    ASSERT_FALSE(entry(id)->popup);
    daemon.call(":1.20", path, interface, "CloseNotification",
                {Value::uint32(id)});
    const auto closed = signals("NotificationClosed");
    ASSERT_EQ(closed.size(), 1u);
    EXPECT_EQ(closed[0].arg(1).as_uint(), 3u);
}

TEST_F(NotificationServiceTest, without_a_token_none_is_sent)
{
    const uint32_t id = notify("a");
    ASSERT_TRUE(service->invoke(id, "default", {}));
    EXPECT_TRUE(signals("ActivationToken").empty());
}

TEST_F(NotificationServiceTest, the_user_dismisses_the_list)
{
    notify("a");
    notify("b");
    service->store().clear();
    EXPECT_EQ(service->store().count(), 0u);
    EXPECT_EQ(signals("NotificationClosed").size(), 2u);
    EXPECT_TRUE(timers.empty());
}

TEST_F(NotificationServiceTest, it_says_what_it_can_and_who_it_is)
{
    const auto capabilities =
            daemon.call(":1.20", path, interface, "GetCapabilities");
    if (!capabilities) {
        FAIL() << "no reply";
    }
    std::vector<std::string> names;
    for (const Value& item : capabilities->arg(0).items()) {
        names.push_back(item.as_string());
    }
    EXPECT_EQ(names, (std::vector<std::string>{"actions", "body", "icon-static",
                                               "persistence"}));

    const auto info =
            daemon.call(":1.20", path, interface, "GetServerInformation");
    if (!info) {
        FAIL() << "no reply";
    }
    EXPECT_EQ(info->arg(0).as_string(), "tiny-shell");
    EXPECT_EQ(info->arg(2).as_string(), "1.2.3");
    EXPECT_EQ(info->arg(3).as_string(), "1.2");
}

TEST_F(NotificationServiceTest, it_describes_itself)
{
    const auto reply = daemon.call(
            ":1.20", path, "org.freedesktop.DBus.Introspectable", "Introspect");
    if (!reply) {
        FAIL() << "no reply";
    }
    const std::string xml = reply->arg(0).as_string();
    for (const char* word :
         {"Notify", "CloseNotification", "GetCapabilities",
          "GetServerInformation", "NotificationClosed", "ActionInvoked"}) {
        EXPECT_NE(xml.find(word), std::string::npos) << word;
    }
}

TEST_F(NotificationServiceTest, other_calls_are_answered_with_an_error)
{
    EXPECT_EQ(error_of("Lock"), tiny::dbus::error::unknown_method);
    EXPECT_EQ(error_of("Notify", args(), "org.example.Other"),
              tiny::dbus::error::unknown_method);
    EXPECT_EQ(service->store().count(), 0u);
}

TEST_F(NotificationServiceTest, a_call_without_an_interface_is_served)
{
    const auto reply = daemon.call(":1.20", path, "", "GetServerInformation");
    if (!reply) {
        FAIL() << "no reply";
    }
    EXPECT_EQ(reply->type, Message::Type::Return);
}

TEST_F(NotificationServiceTest, a_lost_bus_is_no_harm)
{
    const uint32_t id = notify("a");
    daemon.close();
    daemon.pump();
    EXPECT_TRUE(service->store().close(id, CloseReason::Dismissed));
    EXPECT_NO_FATAL_FAILURE(service.reset());
}

TEST_F(NotificationServiceTest, nothing_runs_after_it_is_gone)
{
    notify(args("a", "", 0, 3000));
    service.reset();
    EXPECT_TRUE(timers.empty());
    EXPECT_EQ(timers.run_due(Clock::now() + std::chrono::seconds(10)), 0);
}
