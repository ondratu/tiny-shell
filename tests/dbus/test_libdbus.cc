#include <gtest/gtest.h>

#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "dbus/connect.h"
#include "private_bus.h"

using tiny::dbus::Bus;
using tiny::dbus::bus_address;
using tiny::dbus::BusType;
using tiny::dbus::Message;
using tiny::dbus::Value;

namespace {

TEST(DbusConnectTest, the_variable_names_the_bus)
{
    EXPECT_EQ(bus_address(BusType::Session, "unix:path=/x", "/run"),
              "unix:path=/x");
    EXPECT_EQ(bus_address(BusType::System, "unix:path=/y", nullptr),
              "unix:path=/y");
    EXPECT_EQ(bus_address(BusType::System, "", nullptr),
              "unix:path=/var/run/dbus/system_bus_socket");
}

TEST(DbusConnectTest, without_the_variable_the_socket_of_the_runtime_directory)
{
    char pattern[] = "/tmp/tiny dbus XXXXXX";
    ASSERT_NE(mkdtemp(pattern), nullptr);
    const std::string dir = pattern;
    EXPECT_EQ(bus_address(BusType::Session, nullptr, nullptr), "");
    EXPECT_EQ(bus_address(BusType::Session, nullptr, "relative"), "");
    EXPECT_EQ(bus_address(BusType::Session, nullptr, pattern), "");
    std::ofstream(dir + "/bus") << "not a socket";
    EXPECT_EQ(bus_address(BusType::Session, nullptr, pattern), "");
    std::filesystem::remove(dir + "/bus");
    const int server = socket(AF_UNIX, SOCK_STREAM, 0);
    sockaddr_un address = {};
    address.sun_family = AF_UNIX;
    std::snprintf(address.sun_path, sizeof(address.sun_path), "%s/bus",
                  pattern);
    ASSERT_EQ(bind(server, reinterpret_cast<const sockaddr*>(&address),
                   sizeof(address)),
              0);
    std::string escaped = dir;
    for (size_t at; (at = escaped.find(' ')) != std::string::npos;) {
        escaped.replace(at, 1, "%20");
    }
    EXPECT_EQ(bus_address(BusType::Session, nullptr, pattern),
              "unix:path=" + escaped + "/bus");
    close(server);
    unlink((dir + "/bus").c_str()); // remove_all of OpenBSD keeps a socket
    std::filesystem::remove_all(dir);
}

#ifdef TINY_HAVE_DBUS

TEST(DbusConnectTest, an_address_that_nobody_serves_is_an_error)
{
    EXPECT_TRUE(tiny::dbus::available());
    tiny::Timers timers;
    tiny::FdWatch watches;
    std::string error;
    EXPECT_EQ(tiny::dbus::open_transport("unix:path=/nonexistent/bus", timers,
                                         watches, &error),
              nullptr);
    EXPECT_NE(error, "");
    EXPECT_EQ(tiny::dbus::open_transport("nonsense", timers, watches, nullptr),
              nullptr);
    EXPECT_TRUE(watches.empty());
}

TEST(DbusConnectTest, connect_takes_the_address_of_the_environment)
{
    const char* old = getenv("DBUS_SESSION_BUS_ADDRESS");
    const std::string saved = old == nullptr ? "" : old;
    const char* runtime = getenv("XDG_RUNTIME_DIR");
    const std::string saved_runtime = runtime == nullptr ? "" : runtime;
    unsetenv("DBUS_SESSION_BUS_ADDRESS");
    unsetenv("XDG_RUNTIME_DIR");
    tiny::Timers timers;
    tiny::FdWatch watches;
    std::string error;
    EXPECT_EQ(tiny::dbus::connect(BusType::Session, timers, watches, &error),
              nullptr);
    EXPECT_NE(error.find("DBUS_SESSION_BUS_ADDRESS"), std::string::npos);
    EXPECT_EQ(tiny::dbus::connect(BusType::Session, timers, watches, nullptr),
              nullptr);
    setenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent/bus", 1);
    EXPECT_EQ(tiny::dbus::connect(BusType::Session, timers, watches, &error),
              nullptr);
    const PrivateBus daemon;
    if (daemon.running()) {
        setenv("DBUS_SESSION_BUS_ADDRESS", daemon.address().c_str(), 1);
        EXPECT_NE(
                tiny::dbus::connect(BusType::Session, timers, watches, &error),
                nullptr);
    }
    if (old != nullptr) {
        setenv("DBUS_SESSION_BUS_ADDRESS", saved.c_str(), 1);
    } else {
        unsetenv("DBUS_SESSION_BUS_ADDRESS");
    }
    if (runtime != nullptr) {
        setenv("XDG_RUNTIME_DIR", saved_runtime.c_str(), 1);
    }
}

//! Two connections to a daemon of the test
class DbusLibdbusTest : public ::testing::Test {
  protected:
    void SetUp() override
    {
        if (!daemon.running()) {
            GTEST_SKIP() << "no dbus-daemon: " << daemon.problem();
        }
        server = open();
        client = open();
        ASSERT_TRUE(server && client);
        ASSERT_TRUE(loop([this] {
            return !server->unique_name().empty() &&
                   !client->unique_name().empty();
        }));
    }

    std::unique_ptr<Bus> open()
    {
        std::string error;
        auto transport = tiny::dbus::open_transport(daemon.address(), timers,
                                                    watches, &error);
        EXPECT_TRUE(transport) << error;
        return transport ? std::make_unique<Bus>(std::move(transport), timers)
                         : nullptr;
    }

    //! The event loop until `done` or two seconds passed
    bool loop(const std::function<bool()>& done)
    {
        return run_loop_until(timers, watches, done);
    }

    //! Call the server; the reply, an invalid message without one
    Message ask(const std::string& member, std::vector<Value> args = {})
    {
        Message reply;
        Message call = Message::call(server->unique_name(), "/test",
                                     "org.tiny.Test", member, std::move(args));
        EXPECT_NE(client->call(call,
                               [&reply](const Message& got) { reply = got; }),
                  0u);
        loop([&reply] { return reply.type != Message::Type::Invalid; });
        return reply;
    }

    //! The server gives back the arguments of every call
    void echo()
    {
        server->export_object("/test", [](const Message& call) {
            return Message::reply_to(call, call.args);
        });
    }

    PrivateBus daemon;
    tiny::Timers timers;
    tiny::FdWatch watches;
    std::unique_ptr<Bus> server;
    std::unique_ptr<Bus> client;
};

TEST_F(DbusLibdbusTest, every_type_of_value_arrives_as_it_was_sent)
{
    echo();
    const std::vector<Value> sent = {
            Value::boolean(true),
            Value::byte(200),
            Value::int16(-2),
            Value::uint16(65000),
            Value::int32(-3),
            Value::uint32(4000000000u),
            Value::int64(-5000000000LL),
            Value::uint64(18000000000000000000ULL),
            Value::real(2.25),
            Value::string("příliš žluťoučký"),
            Value::object_path("/a/b"),
            Value::signature_of("a{sv}"),
            Value::bytes(std::string("\x00\x01\xff", 3)),
            Value::bytes(""),
            Value::strings({"a", "b"}),
            Value::strings({}),
            Value::structure({Value::int32(1), Value::string("x")}),
            Value::dictionary({{"key", Value::int32(7)}}),
            Value::variant(Value::array(
                    "(ii)",
                    {Value::structure({Value::int32(1), Value::int32(2)})})),
    };
    const Message reply = ask("Echo", sent);
    ASSERT_EQ(reply.type, Message::Type::Return) << reply.error_text();
    ASSERT_EQ(reply.args.size(), sent.size());
    for (size_t i = 0; i < sent.size(); ++i) {
        EXPECT_EQ(reply.args[i].signature(), sent[i].signature()) << i;
    }
    EXPECT_TRUE(reply.args[0].as_bool());
    EXPECT_EQ(reply.args[1].as_uint(), 200u);
    EXPECT_EQ(reply.args[2].as_int(), -2);
    EXPECT_EQ(reply.args[3].as_uint(), 65000u);
    EXPECT_EQ(reply.args[4].as_int(), -3);
    EXPECT_EQ(reply.args[5].as_uint(), 4000000000u);
    EXPECT_EQ(reply.args[6].as_int(), -5000000000LL);
    EXPECT_EQ(reply.args[7].as_uint(), 18000000000000000000ULL);
    EXPECT_DOUBLE_EQ(reply.args[8].as_real(), 2.25);
    EXPECT_EQ(reply.args[9].as_string(), "příliš žluťoučký");
    EXPECT_EQ(reply.args[10].as_string(), "/a/b");
    EXPECT_EQ(reply.args[11].as_string(), "a{sv}");
    EXPECT_EQ(reply.args[12].as_bytes(), std::string("\x00\x01\xff", 3));
    EXPECT_EQ(reply.args[13].as_bytes(), "");
    EXPECT_EQ(reply.args[14].at(1).as_string(), "b");
    EXPECT_EQ(reply.args[16].at(1).as_string(), "x");
    EXPECT_EQ(reply.args[17].lookup("key").as_int(), 7);
    EXPECT_EQ(reply.args[18].unwrapped().at(0).at(1).as_int(), 2);
}

TEST_F(DbusLibdbusTest, a_file_descriptor_goes_over_the_bus)
{
    int ends[2];
    ASSERT_EQ(pipe(ends), 0);
    server->export_object("/test", [&ends](const Message& call) {
        return Message::reply_to(
                call, {Value::descriptor(
                              std::make_shared<const tiny::dbus::Descriptor>(
                                      dup(ends[1])))});
    });
    const Message reply = ask("Open");
    ASSERT_EQ(reply.type, Message::Type::Return) << reply.error_text();
    const auto handle = reply.arg(0).as_descriptor();
    ASSERT_TRUE(handle);
    EXPECT_EQ(write(handle->get(), "x", 1), 1);
    char got = 0;
    EXPECT_EQ(read(ends[0], &got, 1), 1);
    EXPECT_EQ(got, 'x');
    close(ends[0]);
    close(ends[1]);
}

TEST_F(DbusLibdbusTest, a_signal_arrives_with_its_sender)
{
    Message got;
    client->subscribe(
            {server->unique_name(), "/test", "org.tiny.Test", "Changed", ""},
            [&got](const Message& signal) { got = signal; });
    // the answer says that the rule is in the daemon
    echo();
    ASSERT_EQ(ask("Echo").type, Message::Type::Return);
    EXPECT_TRUE(server->send(Message::signal("/test", "org.tiny.Test",
                                             "Changed", {Value::int32(3)})));
    ASSERT_TRUE(loop([&] { return got.type == Message::Type::Signal; }));
    EXPECT_EQ(got.sender, server->unique_name());
    EXPECT_EQ(got.arg(0).as_int(), 3);
}

TEST_F(DbusLibdbusTest, a_name_is_owned_and_followed)
{
    std::vector<std::string> owners;
    client->watch_name("org.tiny.Test", [&owners](const std::string& owner) {
        owners.push_back(owner);
    });
    ASSERT_TRUE(loop([&] { return owners.size() == 1; }));
    int owned = -1;
    server->request_name("org.tiny.Test",
                         [&owned](bool mine) { owned = mine ? 1 : 0; });
    ASSERT_TRUE(loop([&] { return owners.size() == 2 && owned >= 0; }));
    EXPECT_EQ(owned, 1);
    EXPECT_EQ(owners[1], server->unique_name());
    int second = -1;
    client->request_name("org.tiny.Test",
                         [&second](bool mine) { second = mine ? 1 : 0; });
    ASSERT_TRUE(loop([&] { return second >= 0; }));
    EXPECT_EQ(second, 0);
    server.reset(); // the name goes with the connection
    ASSERT_TRUE(loop([&] { return owners.size() == 3; }));
    EXPECT_EQ(owners[2], "");
}

TEST_F(DbusLibdbusTest, what_is_not_valid_is_not_sent)
{
    const auto refused = [this](const Message& message) {
        return client->call(message, [](const Message&) {}) == 0;
    };
    const Message good =
            Message::call("org.tiny.Test", "/test", "org.tiny.Test", "Do");
    Message bad = good;
    bad.destination = "not a name";
    EXPECT_TRUE(refused(bad));
    bad = good;
    bad.path = "test";
    EXPECT_TRUE(refused(bad));
    bad = good;
    bad.interface = "x";
    EXPECT_TRUE(refused(bad));
    bad = good;
    bad.member = "a b";
    EXPECT_TRUE(refused(bad));
    bad = good;
    bad.path = "/org/freedesktop/DBus/Local";
    EXPECT_TRUE(refused(bad));
    EXPECT_FALSE(client->send(Message::signal("/test", "", "Do")));
    EXPECT_FALSE(client->send(Message()));
    Message reply;
    reply.type = Message::Type::Return;
    EXPECT_FALSE(client->send(reply)); // of no call
    reply.type = Message::Type::Error;
    reply.reply_serial = 1;
    EXPECT_FALSE(client->send(reply)); // no name of the error
    const std::vector<Value> wrong = {
            Value(),
            Value::string(std::string("a\0b", 3)),
            Value::string("\xff\xfe"),
            Value::object_path("x"),
            Value::signature_of("{"),
            Value::descriptor(nullptr),
            Value::array("s", {Value::int32(1)}),
            Value::array("zz", {}),
            Value::array("{sv}", {Value::string("x")}),
            Value::array("{ss}", {Value::entry(Value::string("\xff"),
                                               Value::string("x"))}),
            Value::structure({}),
            Value::structure({Value::string("\xff")}),
            Value::entry(Value::string("a"), Value::string("b")),
            Value::variant(Value()),
            Value::strings({"\xff"}),
    };
    for (size_t i = 0; i < wrong.size(); ++i) {
        bad = good;
        bad.args = {wrong[i]};
        EXPECT_TRUE(refused(bad)) << i;
    }
    Value deep = Value::int32(1);
    for (int i = 0; i < 40; ++i) {
        deep = Value::variant(deep);
    }
    bad.args = {deep};
    EXPECT_TRUE(refused(bad));
    bad.args = std::vector<Value>(300, Value::int32(1));
    EXPECT_TRUE(refused(bad));        // too long a signature
    EXPECT_TRUE(client->connected()); // and libdbus is still happy
}

TEST_F(DbusLibdbusTest, a_message_with_too_many_values_is_refused)
{
    echo();
    const std::vector<Value> many(100001, Value::int32(1));
    const Message reply = ask("Echo", {Value::array("i", many)});
    ASSERT_EQ(reply.type, Message::Type::Error);
    EXPECT_EQ(reply.error_name, tiny::dbus::error::limits);
    // a reply that is too big is an error too, a signal is dropped
    server->export_object("/test", [&many](const Message& call) {
        return Message::reply_to(call, {Value::array("i", many)});
    });
    EXPECT_EQ(ask("Many").error_name, tiny::dbus::error::limits);
    int signals = 0;
    client->subscribe({"", "/test", "org.tiny.Test", "", ""},
                      [&signals](const Message&) { ++signals; });
    echo();
    ASSERT_EQ(ask("Echo").type, Message::Type::Return);
    server->send(Message::signal("/test", "org.tiny.Test", "Big",
                                 {Value::array("i", many)}));
    server->send(Message::signal("/test", "org.tiny.Test", "Small"));
    ASSERT_TRUE(loop([&] { return signals > 0; }));
    EXPECT_EQ(signals, 1);
}

TEST_F(DbusLibdbusTest, many_messages_are_handled_over_several_rounds)
{
    int signals = 0;
    client->subscribe({"", "/test", "org.tiny.Test", "", ""},
                      [&signals](const Message&) { ++signals; });
    echo();
    ASSERT_EQ(ask("Echo").type, Message::Type::Return);
    // big ones too: the socket is full, so libdbus waits to write
    for (int i = 0; i < 500; ++i) {
        server->send(Message::signal("/test", "org.tiny.Test", "Tick",
                                     {Value::bytes(std::string(4096, 'x'))}));
    }
    EXPECT_TRUE(loop([&] { return signals == 500; }));
}

TEST_F(DbusLibdbusTest, a_daemon_that_goes_away_closes_the_bus)
{
    int closed = 0;
    client->on_closed = [&closed] { ++closed; };
    std::string error;
    client->call(Message::call(server->unique_name(), "/test", "org.tiny.Test",
                               "Never"),
                 [&error](const Message& reply) { error = reply.error_name; });
    server->export_object("/test", [this](const Message& call) {
        daemon.stop();
        return Message::reply_to(call);
    });
    ASSERT_TRUE(loop([&] { return closed > 0; }));
    EXPECT_FALSE(client->connected());
    EXPECT_NE(error, "");
    EXPECT_EQ(client->call(Message::call("a.b", "/", "a.b", "X")), 0u);
}

#else

TEST(DbusConnectTest, a_build_without_dbus_says_so)
{
    EXPECT_FALSE(tiny::dbus::available());
    tiny::Timers timers;
    tiny::FdWatch watches;
    std::string error;
    EXPECT_EQ(
            tiny::dbus::open_transport("unix:path=/x", timers, watches, &error),
            nullptr);
    EXPECT_NE(error.find("DBUS"), std::string::npos);
    EXPECT_EQ(tiny::dbus::open_transport("unix:path=/x", timers, watches,
                                         nullptr),
              nullptr);
}

#endif // TINY_HAVE_DBUS

} // namespace
