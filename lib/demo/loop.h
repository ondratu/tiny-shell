#pragma once

#include <X11/Xlib.h>

#include <chrono>
#include <functional>
#include <map>

#include "fd_watch.h"
#include "timers.h"
#include "xft_window.h"

namespace tiny::demo {

/**
 * @short The event loop of tiny-demo: the events of X, the timers and the
 * descriptors.
 *
 * The events go to the handlers of the widgets and to the windows that were
 * added, so there can be more of them (`XftWindow::run()` serves one only).
 */
class Loop {
  public:
    explicit Loop(::Display* display);

    Loop(const Loop&) = delete;
    Loop& operator=(const Loop&) = delete;

    tiny::Timers& get_timers() { return timers; }
    tiny::FdWatch& get_watches() { return watches; }

    //! Give the events of the window to it, until `remove()`; `closed` is
    //! called after an event that closed it, and may remove and destroy it
    void add(tiny::XftWindow& window, std::function<void()> closed = {});
    void remove(const tiny::XftWindow& window);

    void dispatch(XEvent& e);

    /**
     * @short Handle what is there, else wait for the next thing and handle it.
     *
     * It waits at most `limit`; a negative limit is for ever.
     */
    void step(std::chrono::milliseconds limit);

    //! Steps until `stop` is true
    void run_until(const std::function<bool()>& stop);

  private:
    //! Handle the events that are queued; false when there was none
    bool drain();

    ::Display* display;
    tiny::Timers timers;
    tiny::FdWatch watches;
    struct Added {
        tiny::XftWindow* window;
        std::function<void()> closed;
    };
    std::map<::Window, Added> windows;
};

} // namespace tiny::demo
