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
    }
}

void HotCorner::set_events(long mask)
{
    Widget::set_events(mask | EnterWindowMask);
    connect(EnterNotify, [this](const XEvent& e) { on_enter_notify(e); });
}

void HotCorner::on_enter_notify(const XEvent& e)
{
    constexpr unsigned buttons =
            Button1Mask | Button2Mask | Button3Mask | Button4Mask | Button5Mask;
    // a grab (a menu opens or closes, a drag ends) is not the pointer arriving
    if (e.xcrossing.mode != NotifyNormal || (e.xcrossing.state & buttons)) {
        return;
    }
    on_reach(this, e);
}

} // namespace tiny::wm
