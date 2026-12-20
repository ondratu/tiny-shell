#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "fake_bus.h"
#include "wm/portal_settings.h"

using tiny::Variant;
using tiny::dbus::Message;
using tiny::dbus::Value;
using tiny::wm::PortalSettings;

namespace {

constexpr const char* path = "/org/freedesktop/portal/desktop";
constexpr const char* interface = "org.freedesktop.impl.portal.Settings";
constexpr const char* name = "org.freedesktop.impl.portal.desktop.tiny-shell";
constexpr const char* portal_name = "org.freedesktop.portal.Desktop";
constexpr const char* portal_interface = "org.freedesktop.portal.Settings";

class PortalSettingsTest : public ::testing::Test {
  protected:
    void start(Variant variant)
    {
        service = std::make_unique<PortalSettings>(daemon.connect(timers),
                                                   variant);
        daemon.pump();
    }

    std::optional<Message> ask(const char* member, std::vector<Value> args,
                               const char* of = interface)
    {
        return daemon.call(":1.30", path, of, member, std::move(args));
    }

    //! The `color-scheme` that `Read` gives, 0 when it is an error
    unsigned scheme()
    {
        const auto reply =
                ask("Read", {Value::string("org.freedesktop.appearance"),
                             Value::string("color-scheme")});
        return reply && reply->type == Message::Type::Return
                       ? static_cast<unsigned>(reply->arg(0).as_uint())
                       : 0;
    }

    tiny::Timers timers;
    FakeDaemon daemon;
    std::unique_ptr<PortalSettings> service;
};

} // namespace

TEST_F(PortalSettingsTest, the_name_is_asked_for_and_given_back)
{
    start(Variant::Dark);
    ASSERT_EQ(daemon.sent_of("RequestName").size(), 1u);
    EXPECT_EQ(daemon.sent_of("RequestName")[0].arg(0).as_string(), name);
    service.reset();
    EXPECT_EQ(daemon.sent_of("ReleaseName").size(), 1u);
}

TEST_F(PortalSettingsTest, the_dark_look_is_1_and_the_light_one_is_2)
{
    start(Variant::Dark);
    EXPECT_EQ(scheme(), 1u);
    service->set_variant(Variant::Light);
    EXPECT_EQ(scheme(), 2u);
    const auto one =
            ask("ReadOne", {Value::string("org.freedesktop.appearance"),
                            Value::string("color-scheme")});
    if (!one) {
        FAIL() << "no reply";
    }
    EXPECT_EQ(one->arg(0).as_uint(), 2u);
    EXPECT_EQ(PortalSettings::color_scheme_of(Variant::Dark), 1u);
    EXPECT_EQ(PortalSettings::color_scheme_of(Variant::Light), 2u);
}

TEST_F(PortalSettingsTest, a_change_of_the_look_is_told_once)
{
    start(Variant::Light);
    service->set_variant(Variant::Light); // the same, nothing to tell
    EXPECT_TRUE(daemon.sent_of("SettingChanged").empty());

    service->set_variant(Variant::Dark);
    const auto signals = daemon.sent_of("SettingChanged");
    ASSERT_EQ(signals.size(), 1u);
    EXPECT_EQ(signals[0].path, path);
    EXPECT_EQ(signals[0].interface, interface);
    EXPECT_EQ(signals[0].arg(0).as_string(), "org.freedesktop.appearance");
    EXPECT_EQ(signals[0].arg(1).as_string(), "color-scheme");
    EXPECT_EQ(signals[0].arg(2).as_uint(), 1u);
}

TEST_F(PortalSettingsTest, read_all_gives_the_namespaces_that_are_asked_for)
{
    start(Variant::Dark);
    const auto scheme_in = [this](const std::vector<std::string>& patterns)
            -> std::pair<size_t, unsigned> {
        const auto reply = ask("ReadAll", {Value::strings(patterns)});
        if (!reply || reply->type != Message::Type::Return) {
            return {99, 0};
        }
        const Value& all = reply->arg(0);
        const size_t count = all.items().size();
        return {count, count == 0 ? 0u
                                  : static_cast<unsigned>(
                                            all.items()[0]
                                                    .at(1)
                                                    .lookup("color-scheme")
                                                    .as_uint())};
    };
    using Answer = std::pair<size_t, unsigned>;
    EXPECT_EQ(scheme_in({}), (Answer{1, 1}));
    EXPECT_EQ(scheme_in({"org.freedesktop.appearance"}), (Answer{1, 1}));
    EXPECT_EQ(scheme_in({"org.freedesktop*"}), (Answer{1, 1}));
    EXPECT_EQ(scheme_in({"*"}), (Answer{1, 1}));
    EXPECT_EQ(scheme_in({"org.gnome.desktop.interface"}), (Answer{0, 0}));
    EXPECT_EQ(scheme_in({"org.freedesktop.appearanc"}), (Answer{0, 0}));
    EXPECT_EQ(scheme_in({""}), (Answer{0, 0}));
}

TEST_F(PortalSettingsTest, what_it_does_not_have_is_not_found)
{
    start(Variant::Dark);
    const auto error_of = [this](const char* ns, const char* key) {
        const auto reply = ask("Read", {Value::string(ns), Value::string(key)});
        return reply ? reply->error_name : std::string("no reply");
    };
    EXPECT_EQ(error_of("org.freedesktop.appearance", "accent-color"),
              "org.freedesktop.portal.Error.NotFound");
    EXPECT_EQ(error_of("org.gnome.desktop.interface", "color-scheme"),
              "org.freedesktop.portal.Error.NotFound");
}

TEST_F(PortalSettingsTest, the_version_is_a_property)
{
    start(Variant::Dark);
    const auto version =
            ask("Get", {Value::string(interface), Value::string("version")},
                "org.freedesktop.DBus.Properties");
    if (!version) {
        FAIL() << "no reply";
    }
    EXPECT_EQ(version->arg(0).as_uint(), 2u);

    const auto all = ask("GetAll", {Value::string(interface)},
                         "org.freedesktop.DBus.Properties");
    if (!all) {
        FAIL() << "no reply";
    }
    EXPECT_EQ(all->arg(0).lookup("version").as_uint(), 2u);

    const auto other =
            ask("Get",
                {Value::string("org.example.Other"), Value::string("version")},
                "org.freedesktop.DBus.Properties");
    if (!other) {
        FAIL() << "no reply";
    }
    EXPECT_EQ(other->type, Message::Type::Error);
}

TEST_F(PortalSettingsTest, wrong_calls_are_answered_with_an_error)
{
    start(Variant::Dark);
    const auto error_of = [this](const char* member,
                                 std::vector<Value> args = {},
                                 const char* of = interface) {
        const auto reply = ask(member, std::move(args), of);
        return reply ? reply->error_name : std::string("no reply");
    };
    EXPECT_EQ(error_of("Read"), tiny::dbus::error::invalid_args);
    EXPECT_EQ(error_of("Read", {Value::string("a"), Value::uint32(1)}),
              tiny::dbus::error::invalid_args);
    EXPECT_EQ(error_of("ReadAll", {Value::string("a")}),
              tiny::dbus::error::invalid_args);
    EXPECT_EQ(error_of("ReadAll", {Value::array("i", {Value::int32(1)})}),
              tiny::dbus::error::invalid_args);
    EXPECT_EQ(error_of("Get", {}, "org.freedesktop.DBus.Properties"),
              tiny::dbus::error::invalid_args);
    EXPECT_EQ(error_of("Write"), tiny::dbus::error::unknown_method);
    EXPECT_EQ(error_of("Read", {}, "org.example.Other"),
              tiny::dbus::error::unknown_method);
    EXPECT_EQ(error_of("Set", {Value::string(interface)},
                       "org.freedesktop.DBus.Properties"),
              tiny::dbus::error::unknown_method);
}

TEST_F(PortalSettingsTest, it_says_what_it_offers)
{
    start(Variant::Dark);
    const auto reply =
            ask("Introspect", {}, "org.freedesktop.DBus.Introspectable");
    if (!reply) {
        FAIL() << "no reply";
    }
    EXPECT_NE(reply->arg(0).as_string().find("SettingChanged"),
              std::string::npos);
}

TEST_F(PortalSettingsTest, a_name_that_is_taken_is_reported)
{
    FakeDaemon other;
    other.taken.insert(name);
    testing::internal::CaptureStderr();
    const PortalSettings refused(other.connect(timers), Variant::Dark);
    other.pump();
    EXPECT_NE(testing::internal::GetCapturedStderr().find(name),
              std::string::npos);
}

//! The portal itself, which the programs ask (libadwaita): the shell is it
//! when there is no `xdg-desktop-portal` to start
TEST_F(PortalSettingsTest, without_a_portal_the_shell_is_it)
{
    daemon.answer("ListActivatableNames",
                  {Value::strings({"org.freedesktop.DBus", "org.example"})});
    start(Variant::Dark);
    const auto requests = daemon.sent_of("RequestName");
    ASSERT_EQ(requests.size(), 2u);
    EXPECT_EQ(requests[1].arg(0).as_string(), portal_name);
    // no replacing of a name, no queue
    EXPECT_EQ(requests[1].arg(1).as_uint(), 4u);

    const auto reply = ask("ReadOne",
                           {Value::string("org.freedesktop.appearance"),
                            Value::string("color-scheme")},
                           portal_interface);
    if (!reply) {
        FAIL() << "no reply";
    }
    EXPECT_EQ(reply->arg(0).as_uint(), 1u);

    service.reset();
    EXPECT_EQ(daemon.sent_of("ReleaseName").size(), 2u);
}

TEST_F(PortalSettingsTest, the_old_read_of_the_portal_wraps_the_value_twice)
{
    start(Variant::Light);
    const auto args =
            std::vector<Value>{Value::string("org.freedesktop.appearance"),
                               Value::string("color-scheme")};
    const auto old = ask("Read", args, portal_interface);
    const auto backend = ask("Read", args);
    if (!old || !backend) {
        FAIL() << "no reply";
    }
    EXPECT_EQ(backend->arg(0).as_uint(), 2u);
    EXPECT_EQ(old->arg(0).as_uint(), 2u);
    // the depth of the variants: one for the backend, two for the portal
    ASSERT_EQ(old->args.size(), 1u);
    ASSERT_EQ(backend->args.size(), 1u);
    EXPECT_EQ(backend->args[0].items().front().type(), 'u');
    EXPECT_EQ(old->args[0].items().front().type(), 'v');
}

TEST_F(PortalSettingsTest,
       the_change_is_told_to_the_programs_that_ask_the_portal)
{
    daemon.answer("ListActivatableNames", {Value::strings({})});
    start(Variant::Light);
    service->set_variant(Variant::Dark);
    const auto signals = daemon.sent_of("SettingChanged");
    ASSERT_EQ(signals.size(), 2u);
    EXPECT_EQ(signals[0].interface, interface);
    EXPECT_EQ(signals[1].interface, portal_interface);
    EXPECT_EQ(signals[1].path, path);
    EXPECT_EQ(signals[1].arg(2).as_uint(), 1u);
}

TEST_F(PortalSettingsTest, a_portal_that_can_be_started_is_left_to_start)
{
    daemon.answer("ListActivatableNames",
                  {Value::strings({"org.freedesktop.portal.Desktop"})});
    start(Variant::Dark);
    EXPECT_EQ(daemon.sent_of("RequestName").size(), 1u);
    service->set_variant(Variant::Light);
    EXPECT_EQ(daemon.sent_of("SettingChanged").size(), 1u);
    service.reset();
    EXPECT_EQ(daemon.sent_of("ReleaseName").size(), 1u);
}

TEST_F(PortalSettingsTest, a_portal_that_runs_keeps_its_name_and_the_signals)
{
    daemon.answer("ListActivatableNames", {Value::strings({})});
    daemon.taken.insert(portal_name);
    testing::internal::CaptureStderr();
    start(Variant::Dark);
    EXPECT_EQ(testing::internal::GetCapturedStderr(), "");
    service->set_variant(Variant::Light);
    EXPECT_EQ(daemon.sent_of("SettingChanged").size(), 1u);
    service.reset();
    EXPECT_EQ(daemon.sent_of("ReleaseName").size(), 1u);
}

TEST_F(PortalSettingsTest, no_answer_about_the_names_means_no_portal_name)
{
    daemon.fail("ListActivatableNames",
                "org.freedesktop.DBus.Error.AccessDenied");
    start(Variant::Dark);
    EXPECT_EQ(daemon.sent_of("RequestName").size(), 1u);
}
