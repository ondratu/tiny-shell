#include <gtest/gtest.h>

#include <fcntl.h>
#include <unistd.h>

#include <limits>
#include <memory>

#include "dbus/message.h"
#include "dbus/value.h"

using tiny::dbus::Descriptor;
using tiny::dbus::Match;
using tiny::dbus::Message;
using tiny::dbus::Value;

TEST(DbusValueTest, the_signature_names_the_type)
{
    EXPECT_EQ(Value().signature(), "");
    EXPECT_EQ(Value::boolean(true).signature(), "b");
    EXPECT_EQ(Value::byte(1).signature(), "y");
    EXPECT_EQ(Value::int16(-1).signature(), "n");
    EXPECT_EQ(Value::uint16(1).signature(), "q");
    EXPECT_EQ(Value::int32(-1).signature(), "i");
    EXPECT_EQ(Value::uint32(1).signature(), "u");
    EXPECT_EQ(Value::int64(-1).signature(), "x");
    EXPECT_EQ(Value::uint64(1).signature(), "t");
    EXPECT_EQ(Value::real(1.5).signature(), "d");
    EXPECT_EQ(Value::string("a").signature(), "s");
    EXPECT_EQ(Value::object_path("/a").signature(), "o");
    EXPECT_EQ(Value::signature_of("ai").signature(), "g");
    EXPECT_EQ(Value::descriptor(nullptr).signature(), "h");
    EXPECT_EQ(Value::strings({}).signature(), "as");
    EXPECT_EQ(Value::bytes("ab").signature(), "ay");
    EXPECT_EQ(Value::variant(Value::int32(1)).signature(), "v");
    EXPECT_EQ(
            Value::structure({Value::int32(1), Value::string("a")}).signature(),
            "(is)");
    EXPECT_EQ(Value::entry(Value::string("a"), Value::int32(1)).signature(),
              "{si}");
    EXPECT_EQ(Value::dictionary({}).signature(), "a{sv}");
}

TEST(DbusValueTest, the_readers_give_the_value_or_the_fallback)
{
    EXPECT_TRUE(Value::boolean(true).as_bool());
    EXPECT_TRUE(Value::int32(0).as_bool(true));
    EXPECT_EQ(Value::int16(-3).as_int(), -3);
    EXPECT_EQ(Value::int32(-3).as_int(), -3);
    EXPECT_EQ(Value::int64(-3).as_int(), -3);
    EXPECT_EQ(Value::byte(200).as_int(), 200);
    EXPECT_EQ(Value::uint16(9).as_uint(), 9u);
    EXPECT_EQ(Value::int32(9).as_uint(), 9u);
    EXPECT_EQ(Value::int32(-9).as_uint(5), 5u);
    EXPECT_EQ(Value::uint64(std::numeric_limits<uint64_t>::max()).as_int(7), 7);
    EXPECT_EQ(Value::string("9").as_int(4), 4);
    EXPECT_DOUBLE_EQ(Value::real(2.5).as_real(), 2.5);
    EXPECT_DOUBLE_EQ(Value::int32(2).as_real(1.0), 1.0);
    EXPECT_EQ(Value::object_path("/a").as_string(), "/a");
    EXPECT_EQ(Value::int32(1).as_string(), "");
    EXPECT_EQ(Value::string("a").as_bytes(), "");
    EXPECT_EQ(Value::string("a").element(), "");
    EXPECT_EQ(Value::int32(1).as_descriptor(), nullptr);
}

TEST(DbusValueTest, an_array_of_bytes_is_one_string)
{
    const Value data = Value::array("y", {Value::byte('a'), Value::byte('b')});
    EXPECT_EQ(data.as_bytes(), "ab");
    EXPECT_EQ(data.element(), "y");
    EXPECT_TRUE(data.items().empty());
}

TEST(DbusValueTest, variants_are_looked_through)
{
    const Value twice = Value::variant(Value::variant(Value::int32(4)));
    EXPECT_EQ(twice.unwrapped().as_int(), 4);
    const Value list = Value::array("v", {twice});
    EXPECT_EQ(list.at(0).as_int(), 4);
    EXPECT_FALSE(list.at(1).valid());
}

TEST(DbusValueTest, a_dictionary_is_looked_up_by_its_key)
{
    const Value dict = Value::dictionary(
            {{"name", Value::string("x")}, {"size", Value::int32(3)}});
    EXPECT_EQ(dict.lookup("name").as_string(), "x");
    EXPECT_EQ(Value::variant(dict).lookup("size").as_int(), 3);
    EXPECT_FALSE(dict.lookup("other").valid());
    EXPECT_FALSE(Value::string("name").lookup("name").valid());
    EXPECT_FALSE(Value::strings({"name"}).lookup("name").valid());
}

TEST(DbusValueTest, a_descriptor_is_closed_on_exec_and_with_its_owner)
{
    int ends[2];
    ASSERT_EQ(pipe(ends), 0);
    {
        const auto owner = std::make_shared<const Descriptor>(ends[0]);
        const Value value = Value::descriptor(owner);
        EXPECT_EQ(value.as_descriptor()->get(), ends[0]);
        EXPECT_NE(fcntl(ends[0], F_GETFD) & FD_CLOEXEC, 0);
    }
    EXPECT_EQ(fcntl(ends[0], F_GETFD), -1);
    close(ends[1]);
    const Descriptor none(-1);
    EXPECT_EQ(none.get(), -1);
}

TEST(DbusMessageTest, a_reply_goes_back_to_the_sender_of_the_call)
{
    Message call = Message::call("a.b", "/a", "a.b", "Do");
    call.sender = ":1.2";
    call.serial = 7;
    const Message reply = Message::reply_to(call, {Value::int32(1)});
    EXPECT_EQ(reply.type, Message::Type::Return);
    EXPECT_EQ(reply.destination, ":1.2");
    EXPECT_EQ(reply.reply_serial, 7u);
    EXPECT_EQ(reply.arg(0).as_int(), 1);
    EXPECT_FALSE(reply.arg(1).valid());
    const Message error = Message::error_to(call, "a.b.Bad", "broken");
    EXPECT_EQ(error.type, Message::Type::Error);
    EXPECT_EQ(error.error_text(), "broken");
    Message silent = error;
    silent.args.clear();
    EXPECT_EQ(silent.error_text(), "a.b.Bad");
}

TEST(DbusMessageTest, bus_names_are_checked)
{
    using tiny::dbus::valid_bus_name;
    EXPECT_TRUE(valid_bus_name(":1.42"));
    EXPECT_TRUE(valid_bus_name("org.kde.StatusNotifierItem-12-1"));
    EXPECT_FALSE(valid_bus_name(""));
    EXPECT_FALSE(valid_bus_name("single"));
    EXPECT_FALSE(valid_bus_name("org..kde"));
    EXPECT_FALSE(valid_bus_name("org.kde."));
    EXPECT_FALSE(valid_bus_name(".org"));
    EXPECT_FALSE(valid_bus_name("org.1kde"));
    EXPECT_FALSE(valid_bus_name("org.k de"));
    EXPECT_FALSE(valid_bus_name(":1"));
    EXPECT_FALSE(valid_bus_name("a." + std::string(300, 'a')));
}

TEST(DbusMessageTest, paths_interfaces_and_members_are_checked)
{
    using tiny::dbus::valid_interface;
    using tiny::dbus::valid_member;
    using tiny::dbus::valid_object_path;
    EXPECT_TRUE(valid_object_path("/"));
    EXPECT_TRUE(valid_object_path("/org/ayatana/Item_1"));
    EXPECT_FALSE(valid_object_path(""));
    EXPECT_FALSE(valid_object_path("org"));
    EXPECT_FALSE(valid_object_path("/org/"));
    EXPECT_FALSE(valid_object_path("//org"));
    EXPECT_FALSE(valid_object_path("/o-rg"));
    EXPECT_TRUE(valid_interface("org.freedesktop.DBus"));
    EXPECT_FALSE(valid_interface("org"));
    EXPECT_FALSE(valid_interface("org.a-b"));
    EXPECT_TRUE(valid_member("Get_1"));
    EXPECT_FALSE(valid_member(""));
    EXPECT_FALSE(valid_member("1Get"));
    EXPECT_FALSE(valid_member("a.b"));
}

TEST(DbusMessageTest, a_match_rule_quotes_its_values)
{
    const Match match{"a.b", "/p", "a.b", "Changed", "it's"};
    EXPECT_EQ(tiny::dbus::match_rule(match),
              "type='signal',sender='a.b',path='/p',interface='a.b',"
              "member='Changed',arg0='it'\\''s'");
    EXPECT_EQ(tiny::dbus::match_rule({}), "type='signal'");
}

TEST(DbusMessageTest, a_match_compares_all_but_the_sender)
{
    const Message signal =
            Message::signal("/p", "a.b", "Changed", {Value::string("x")});
    EXPECT_TRUE(tiny::dbus::matches({}, signal));
    EXPECT_TRUE(tiny::dbus::matches({"other", "/p", "a.b", "Changed", "x"},
                                    signal));
    EXPECT_FALSE(tiny::dbus::matches({"", "/q", "", "", ""}, signal));
    EXPECT_FALSE(tiny::dbus::matches({"", "", "a.c", "", ""}, signal));
    EXPECT_FALSE(tiny::dbus::matches({"", "", "", "Gone", ""}, signal));
    EXPECT_FALSE(tiny::dbus::matches({"", "", "", "", "y"}, signal));
}
