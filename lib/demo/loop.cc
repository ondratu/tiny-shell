#include "demo/loop.h"

#include <poll.h>

#include <algorithm>
#include <utility>
#include <vector>

#include "object.h"
#include "x_util.h"

namespace tiny {
extern Handlers handlers;
}

namespace tiny::demo {

Loop::Loop(::Display* display_arg): display(display_arg) {}

void Loop::add(tiny::XftWindow& window, std::function<void()> closed)
{
    windows[window.get_window()] = {&window, std::move(closed)};
}

void Loop::remove(const tiny::XftWindow& window)
{
    windows.erase(window.get_window());
}

void Loop::dispatch(XEvent& e)
{
    // also the events of windows that are not added: an input method has some
    if (XFilterEvent(&e, None) != 0) {
        return;
    }
    const std::pair<uint16_t, ::Window> key(e.type, tiny::window_of_event(e));
    tiny::handlers.call_handler(key, e);
    const auto it = windows.find(e.xany.window);
    if (it == windows.end()) {
        return;
    }
    tiny::XftWindow& window = *it->second.window;
    const bool ran = window.is_running();
    window.handle(e);
    if (ran && !window.is_running() && it->second.closed) {
        const auto closed = it->second.closed; // it may remove the window
        closed();
    }
}

bool Loop::drain()
{
    // only what is there now, so a stream of events can't stop the timers
    int count = XPending(display);
    const bool any = count > 0;
    for (; count > 0; --count) {
        XEvent e;
        XNextEvent(display, &e);
        dispatch(e);
    }
    return any;
}

void Loop::step(std::chrono::milliseconds limit)
{
    bool busy = drain();
    busy = timers.run_due() > 0 || busy;

    std::vector<pollfd> fds = {{ConnectionNumber(display), POLLIN, 0}};
    std::vector<tiny::FdWatch::Id> watched;
    watches.prepare(fds, watched);

    // XPending flushes the requests, and a round trip of a handler may have
    // read events into the queue: poll() would not see those
    int wait = busy || XPending(display) > 0 ? 0 : timers.timeout_ms();
    if (limit.count() >= 0) {
        const int most = static_cast<int>(limit.count());
        wait = wait < 0 ? most : std::min(wait, most);
    }
    if (poll(fds.data(), tiny::poll_count(fds), wait) > 0) {
        watches.dispatch(fds, watched, 1);
    }
}

void Loop::run_until(const std::function<bool()>& stop)
{
    while (!stop()) {
        step(std::chrono::milliseconds(-1));
    }
}

} // namespace tiny::demo
