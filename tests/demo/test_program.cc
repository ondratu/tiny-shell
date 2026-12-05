#include "helpers.h"

#include <chrono>
#include <functional>
#include <sstream>
#include <thread>

#include "demo/program.h"
#include "fake_bus.h"

using tiny::demo::Options;

namespace {

struct Ran {
    explicit Ran(const std::vector<std::string>& args):
        status(tiny::demo::run_program(args, out, err))
    {}

    std::ostringstream out;
    std::ostringstream err;
    int status;
};

} // namespace

TEST(DemoProgramTest, the_command_line_is_read)
{
    Options options;
    std::string error;
    ASSERT_TRUE(parse_options({}, options, error));
    EXPECT_EQ(options.mode, Options::Mode::Window);
    ASSERT_TRUE(parse_options({"--strict", "--run", "a"}, options, error));
    EXPECT_EQ(options.mode, Options::Mode::Run);
    EXPECT_EQ(options.script, "a");
    EXPECT_TRUE(options.strict);
    ASSERT_TRUE(parse_options({"list"}, options, error));
    EXPECT_EQ(options.mode, Options::Mode::List);
    ASSERT_TRUE(parse_options({"-h"}, options, error));
    EXPECT_EQ(options.mode, Options::Mode::Help);
    EXPECT_FALSE(parse_options({"--run"}, options, error));
    EXPECT_FALSE(parse_options({"list", "--run", "a"}, options, error));
    EXPECT_FALSE(parse_options({"list", "list"}, options, error));
    EXPECT_FALSE(parse_options({"--nonsense"}, options, error));
}

TEST(DemoProgramTest, help_and_list_say_what_there_is)
{
    const Ran help({"--help"});
    EXPECT_EQ(help.status, 0);
    EXPECT_NE(help.out.str().find("--run"), std::string::npos);
    const Ran list({"list"});
    EXPECT_EQ(list.status, 0);
    EXPECT_NE(list.out.str().find("wm info"), std::string::npos);
}

TEST(DemoProgramTest, a_wrong_command_line_or_script_gives_2)
{
    const Ran line({"--nonsense"});
    EXPECT_EQ(line.status, 2);
    EXPECT_NE(line.err.str().find("unknown argument"), std::string::npos);
    const Ran script({"--run", "nonsense"});
    EXPECT_EQ(script.status, 2);
    EXPECT_NE(script.out.str().find("unknown command"), std::string::npos);
}

TEST(DemoProgramTest, a_script_runs_and_gives_a_line_for_every_command)
{
    const Ran ran({"--run", "sleep 0.01; wm info"});
    EXPECT_EQ(ran.status, 0) << ran.out.str();
    EXPECT_NE(ran.out.str().find(R"({"command":"sleep","status":"ok")"),
              std::string::npos);
    EXPECT_NE(ran.out.str().find(R"("command":"wm info")"), std::string::npos);
    // there is no window manager here
    EXPECT_EQ(Ran({"--strict", "--run", "wm info"}).status, 1);
}

TEST(DemoProgramTest, without_a_session_bus_its_commands_are_unsupported)
{
    // never the bus of the one who runs the tests
    const EnvVar bus("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent");
    const Ran ran({"--run", "notify caps; inhibit state"});
    EXPECT_EQ(ran.status, 0) << ran.out.str();
    EXPECT_NE(ran.out.str().find(R"("status":"unsupported")"),
              std::string::npos);
    EXPECT_EQ(Ran({"--strict", "--run", "inhibit on"}).status, 1);
}

TEST(DemoProgramTest, the_events_of_a_script_are_printed_between_the_replies)
{
    using Message = FakeDaemon::Message;
    using Value = FakeDaemon::Value;
    constexpr const char* server = ":1.5";
    FakeDaemon daemon;
    daemon.owners["org.freedesktop.Notifications"] = server;
    daemon.answer("Notify", {Value::uint32(7)});
    daemon.on("CloseNotification", [&daemon](const Message& call) {
        daemon.signal(server, "/org/freedesktop/Notifications",
                      "org.freedesktop.Notifications", "NotificationClosed",
                      {Value::uint32(7), Value::uint32(3)});
        return Message::reply_to(call, {});
    });
    // the daemon is served by the loop of the program
    std::function<void(tiny::Timers&)> serve = [&](tiny::Timers& timers) {
        timers.after(std::chrono::milliseconds(2),
                     [&serve, &timers] { serve(timers); });
        daemon.pump();
    };
    const tiny::demo::BusConnect connect = [&](tiny::Timers& timers,
                                               tiny::FdWatch&, std::string&) {
        auto bus = daemon.connect(timers);
        serve(timers);
        return bus;
    };
    std::ostringstream out;
    std::ostringstream err;
    EXPECT_EQ(tiny::demo::run_program({"--run", "notify send Hi; notify close"},
                                      out, err, connect),
              0);
    EXPECT_NE(out.str().find(R"({"event":"notification.closed")"),
              std::string::npos)
            << out.str();
}

TEST(DemoProgramTest, the_window_has_the_dialogs_and_the_theme)
{
    const Ran ran({"--run", "theme set light; dialog open; theme set dark; "
                            "dialog close"});
    EXPECT_EQ(ran.status, 0) << ran.out.str();
    EXPECT_NE(ran.out.str().find(R"("command":"dialog close","status":"ok")"),
              std::string::npos)
            << ran.out.str();
}

TEST(DemoProgramTest, the_window_ends_when_it_is_asked_to_close)
{
    // what the tests before have not sent yet would map their windows now
    XSync(tiny::get_display(), False);
    // the request waits on the root until the window is there, then it is sent
    ::Display* other = XOpenDisplay(nullptr);
    ASSERT_NE(other, nullptr);
    XSelectInput(other, DefaultRootWindow(other), SubstructureNotifyMask);
    XSync(other, False);
    std::thread closer([other] {
        XEvent e;
        do {
            XNextEvent(other, &e);
        } while (e.type != MapNotify);
        XEvent close = {};
        close.xclient.type = ClientMessage;
        close.xclient.window = e.xmap.window;
        close.xclient.message_type = XInternAtom(other, "WM_PROTOCOLS", False);
        close.xclient.format = 32;
        close.xclient.data.l[0] = static_cast<long>(
                XInternAtom(other, "WM_DELETE_WINDOW", False));
        XSendEvent(other, e.xmap.window, False, NoEventMask, &close);
        XFlush(other);
    });
    const Ran ran({});
    closer.join();
    XCloseDisplay(other);
    EXPECT_EQ(ran.status, 0);
}
