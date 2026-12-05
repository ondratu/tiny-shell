#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "fake_bus.h"
#include "wm/screen_saver_service.h"

using tiny::dbus::Message;
using tiny::dbus::Value;
using tiny::wm::ScreenSaverService;

namespace {

constexpr const char* path = "/org/freedesktop/ScreenSaver";
constexpr const char* interface = "org.freedesktop.ScreenSaver";

class ScreenSaverServiceTest : public ::testing::Test {
  protected:
    void SetUp() override
    {
        service = std::make_unique<ScreenSaverService>(daemon.connect(timers));
        service->on_changed = [this] {
            changes.push_back(service->inhibited());
        };
        daemon.pump();
    }

    //! The cookie of a new inhibition, 0 when it is refused
    uint32_t inhibit(const std::string& sender, const char* at = path)
    {
        const auto reply =
                daemon.call(sender, at, interface, "Inhibit",
                            {Value::string("player"), Value::string("a film")});
        daemon.pump();
        if (!reply || reply->type != Message::Type::Return) {
            return 0;
        }
        return static_cast<uint32_t>(reply->arg(0).as_uint());
    }

    Message::Type uninhibit(const std::string& sender, Value cookie)
    {
        const auto reply = daemon.call(sender, path, interface, "UnInhibit",
                                       {std::move(cookie)});
        daemon.pump();
        return reply ? reply->type : Message::Type::Invalid;
    }

    tiny::Timers timers;
    FakeDaemon daemon;
    std::unique_ptr<ScreenSaverService> service;
    std::vector<bool> changes;
};

} // namespace

TEST_F(ScreenSaverServiceTest, the_name_is_asked_for_and_given_back)
{
    ASSERT_EQ(daemon.sent_of("RequestName").size(), 1u);
    EXPECT_EQ(daemon.sent_of("RequestName")[0].arg(0).as_string(), interface);

    service.reset();
    EXPECT_EQ(daemon.sent_of("ReleaseName").size(), 1u);
}

TEST_F(ScreenSaverServiceTest, an_inhibition_lasts_until_it_is_taken_back)
{
    EXPECT_FALSE(service->inhibited());
    const uint32_t first = inhibit(":1.20");
    const uint32_t second = inhibit(":1.21");
    EXPECT_NE(first, 0u);
    EXPECT_NE(second, first);
    EXPECT_TRUE(service->inhibited());

    EXPECT_EQ(uninhibit(":1.20", Value::uint32(first)), Message::Type::Return);
    EXPECT_TRUE(service->inhibited()); // the other one holds
    EXPECT_EQ(uninhibit(":1.21", Value::uint32(second)), Message::Type::Return);
    EXPECT_FALSE(service->inhibited());
    EXPECT_EQ(changes, (std::vector<bool>{true, false}));
}

TEST_F(ScreenSaverServiceTest, the_old_path_answers_too)
{
    EXPECT_NE(inhibit(":1.20", "/ScreenSaver"), 0u);
    EXPECT_TRUE(service->inhibited());
}

TEST_F(ScreenSaverServiceTest, a_program_that_leaves_the_bus_holds_nothing)
{
    inhibit(":1.20");
    inhibit(":1.20");
    const uint32_t other = inhibit(":1.21");

    daemon.set_owner(":1.20", "");
    daemon.pump();
    EXPECT_EQ(service->size(), 1u);
    EXPECT_EQ(uninhibit(":1.21", Value::uint32(other)), Message::Type::Return);
    EXPECT_FALSE(service->inhibited());
}

TEST_F(ScreenSaverServiceTest, a_program_that_is_gone_already_holds_nothing)
{
    daemon.fail("GetNameOwner", "org.freedesktop.DBus.Error.NameHasNoOwner");
    inhibit(":1.20");
    EXPECT_FALSE(service->inhibited());
}

TEST_F(ScreenSaverServiceTest, a_lost_bus_ends_every_inhibition)
{
    inhibit(":1.20");
    daemon.close();
    daemon.pump();
    EXPECT_FALSE(service->inhibited());
}

TEST_F(ScreenSaverServiceTest, only_the_program_that_asked_can_take_it_back)
{
    const uint32_t cookie = inhibit(":1.20");
    EXPECT_EQ(uninhibit(":1.99", Value::uint32(cookie)), Message::Type::Error);
    EXPECT_EQ(uninhibit(":1.20", Value::uint32(cookie + 7)),
              Message::Type::Error);
    EXPECT_EQ(uninhibit(":1.20", Value::string("1")), Message::Type::Error);
    EXPECT_TRUE(service->inhibited());
}

TEST_F(ScreenSaverServiceTest, wrong_calls_are_answered_with_an_error)
{
    const auto error_of = [this](const char* member,
                                 std::vector<Value> args = {},
                                 const char* of = interface) {
        const auto reply =
                daemon.call(":1.20", path, of, member, std::move(args));
        return reply ? reply->error_name : std::string("no reply");
    };
    EXPECT_EQ(error_of("Inhibit"), tiny::dbus::error::invalid_args);
    EXPECT_EQ(error_of("Inhibit", {Value::string("a"), Value::uint32(1)}),
              tiny::dbus::error::invalid_args);
    EXPECT_EQ(error_of("Lock"), tiny::dbus::error::unknown_method);
    EXPECT_EQ(error_of("Inhibit", {}, "org.example.Other"),
              tiny::dbus::error::unknown_method);
    EXPECT_FALSE(service->inhibited());
}

TEST_F(ScreenSaverServiceTest, one_program_cannot_hold_without_a_limit)
{
    for (size_t i = 0; i < ScreenSaverService::max_per_program; ++i) {
        ASSERT_NE(inhibit(":1.20"), 0u);
    }
    EXPECT_EQ(inhibit(":1.20"), 0u);
    EXPECT_NE(inhibit(":1.21"), 0u);
}

TEST_F(ScreenSaverServiceTest, nor_can_all_of_them)
{
    for (size_t i = 0; i < ScreenSaverService::max_inhibitions; ++i) {
        const std::string sender =
                ":2." + std::to_string(i / ScreenSaverService::max_per_program);
        ASSERT_NE(inhibit(sender), 0u);
    }
    EXPECT_EQ(inhibit(":1.20"), 0u);
}

TEST_F(ScreenSaverServiceTest, it_says_what_it_offers)
{
    const auto reply = daemon.call(
            ":1.20", path, "org.freedesktop.DBus.Introspectable", "Introspect");
    if (!reply) {
        FAIL() << "no reply";
    }
    EXPECT_NE(reply->arg(0).as_string().find("UnInhibit"), std::string::npos);
}

TEST_F(ScreenSaverServiceTest, a_name_that_is_taken_is_reported)
{
    service.reset();
    FakeDaemon other;
    other.taken.insert(interface);
    testing::internal::CaptureStderr();
    const ScreenSaverService refused(other.connect(timers));
    other.pump();
    EXPECT_NE(testing::internal::GetCapturedStderr().find(interface),
              std::string::npos);
}
