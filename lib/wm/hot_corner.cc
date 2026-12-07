#include "wm/hot_corner.h"

namespace tiny::wm {

HotCorner::HotCorner(): Widget(Type::Input, 1, 1)
{
    name = "hot-corner";
}

HotCorner::~HotCorner()
{
    if (event_done) {
        disconnect(EnterNotify);
        disconnect(LeaveNotify);
    }
}

void HotCorner::set_events(long mask)
{
    Widget::set_events(mask | EnterWindowMask | LeaveWindowMask);
    connect(EnterNotify, [this](const XEvent& e) { on_enter_notify(e); });
    connect(LeaveNotify, [this](const XEvent& e) { on_leave_notify(e); });
}

void HotCorner::settle()
{
    if (!is_realized) {
        return;
    }
    ::Window root_return = None;
    ::Window child = None;
    int root_x = 0;
    int root_y = 0;
    int x = 0;
    int y = 0;
    unsigned mask = 0;
    // the pointer is in the corner when it is in the window (a window of one
    // pixel, so its origin is the pointer)
    if (XQueryPointer(display, parent, &root_return, &child, &root_x, &root_y,
                      &x, &y, &mask)) {
        XWindowAttributes at;
        if (XGetWindowAttributes(display, window, &at) && root_x == at.x &&
            root_y == at.y) {
            armed = false;
        }
    }
}

void HotCorner::on_leave_notify(const XEvent& e)
{
    if (e.xcrossing.mode == NotifyNormal) {
        armed = true;
    }
}

void HotCorner::on_enter_notify(const XEvent& e)
{
    constexpr unsigned buttons =
            Button1Mask | Button2Mask | Button3Mask | Button4Mask | Button5Mask;
    // a grab (a menu opens or closes, a drag ends) is not the pointer arriving
    if (e.xcrossing.mode != NotifyNormal || (e.xcrossing.state & buttons)) {
        return;
    }
    if (!armed) { // the pointer rests here, a window came or went
        return;
    }
    armed = false; // until it has been away
    on_reach(this, e);
}

} // namespace tiny::wm
