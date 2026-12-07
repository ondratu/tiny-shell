#include "wm/dock_reveal.h"

namespace tiny::wm {

DockReveal::DockReveal(int strip): Widget(Type::Input, 1, strip)
{
    name = "dock-reveal";
}

DockReveal::~DockReveal()
{
    if (event_done) {
        disconnect(EnterNotify);
        disconnect(LeaveNotify);
    }
}

void DockReveal::set_events(long mask)
{
    Widget::set_events(mask | EnterWindowMask | LeaveWindowMask);
    connect(EnterNotify, [this](const XEvent& e) { on_enter_notify(e); });
    connect(LeaveNotify, [this](const XEvent& e) { on_leave_notify(e); });
}

void DockReveal::on_enter_notify(const XEvent& e)
{
    on_reach(this, e);
}

void DockReveal::on_leave_notify(const XEvent& e)
{
    if (e.xcrossing.mode == NotifyNormal) {
        on_leave(this, e);
    }
}

} // namespace tiny::wm
