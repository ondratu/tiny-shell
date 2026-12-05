#include "helpers.h"

#include <unistd.h>

#include <memory>

#include "demo/loop.h"

using namespace std::chrono_literals;

namespace {

class TestWindow : public tiny::XftWindow {
  public:
    TestWindow(): XftWindow(tiny::get_display())
    {
        create({"t", "t", "T", 40, 30, 1, 1, 0, false});
    }
    int painted = 0;
    int keys = 0;

  protected:
    void paint() override { ++painted; }
    void on_resize(int, int) override {}
    void on_key(XKeyEvent&) override { ++keys; }
};

void send_key(::Window window)
{
    XEvent e = key_event(window, XK_a);
    XSendEvent(tiny::get_display(), window, False, KeyPressMask, &e);
}

} // namespace

TEST(DemoLoopTest, the_events_go_to_the_windows_and_the_handlers)
{
    tiny::demo::Loop loop(tiny::get_display());
    TestWindow first;
    TestWindow second;
    loop.add(first);
    loop.add(second);
    int handled = 0;
    tiny::EventConnections connections;
    connections.connect(KeyPress, second.get_window(),
                        [&handled](const XEvent&) { ++handled; });
    send_key(first.get_window());
    send_key(second.get_window());
    loop.run_until([&] { return first.keys + second.keys == 2; });
    EXPECT_EQ(first.keys, 1);
    EXPECT_EQ(handled, 1);

    loop.remove(second);
    send_key(second.get_window());
    send_key(first.get_window());
    loop.run_until([&] { return first.keys == 2; });
    EXPECT_EQ(second.keys, 1);
    EXPECT_EQ(handled, 2);
}

TEST(DemoLoopTest, a_window_that_an_event_closed_is_told_once)
{
    tiny::demo::Loop loop(tiny::get_display());
    auto window = std::make_unique<TestWindow>();
    const ::Window id = window->get_window();
    int told = 0;
    loop.add(*window, [&] {
        ++told;
        loop.remove(*window);
        window.reset();
    });
    XEvent close = make_event(ClientMessage);
    close.xany.display = tiny::get_display(); // XFilterEvent() reads it
    close.xclient.window = id;
    close.xclient.format = 32;
    close.xclient.data.l[0] = static_cast<long>(
            XInternAtom(tiny::get_display(), "WM_DELETE_WINDOW", False));
    loop.dispatch(close);
    loop.dispatch(close);
    EXPECT_EQ(told, 1);
}

TEST(DemoLoopTest, the_timers_and_the_descriptors_are_served)
{
    tiny::demo::Loop loop(tiny::get_display());
    bool timed = false;
    loop.get_timers().after(20ms, [&timed] { timed = true; });
    loop.run_until([&timed] { return timed; });

    int ends[2];
    ASSERT_EQ(pipe(ends), 0);
    bool read_it = false;
    const auto watch = loop.get_watches().add(ends[0], [&] {
        char c = 0;
        read_it = read(ends[0], &c, 1) == 1;
    });
    ASSERT_EQ(write(ends[1], "x", 1), 1);
    loop.run_until([&read_it] { return read_it; });
    loop.get_watches().remove(watch);
    close(ends[0]);
    close(ends[1]);
}

TEST(DemoLoopTest, a_step_does_not_wait_longer_than_its_limit)
{
    tiny::demo::Loop loop(tiny::get_display());
    const auto start = std::chrono::steady_clock::now();
    loop.step(10ms);
    loop.get_timers().after(1h, [] {});
    loop.step(10ms);
    EXPECT_LT(std::chrono::steady_clock::now() - start, 5s);
}
