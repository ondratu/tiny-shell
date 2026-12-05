#include "switch.h"

#include <algorithm>

#include "theme.h"
#include "x_util.h"

namespace tiny {

namespace {

//! A bar with round ends that fills the rectangle (it is wider than high)
void fill_pill(::Display* display, ::Window window, GC gc, const Rect& r)
{
    const unsigned int round = x_dim(r.height);
    XFillArc(display, window, gc, r.x, r.y, round, round, 90 * 64, 180 * 64);
    XFillArc(display, window, gc, r.x + r.width - r.height, r.y, round, round,
             -90 * 64, 180 * 64);
    XFillRectangle(display, window, gc, r.x + r.height / 2, r.y,
                   x_uint(r.width - r.height), round);
}

} // namespace

Switch::Switch(int w, int h): Button(w, h)
{
    name = "switch";
}

Switch::~Switch()
{
    if (event_done) {
        disconnect(Expose);
    }
}

void Switch::set_events(long mask)
{
    Button::set_events(ExposureMask | mask);

    connect(Expose, [this](const XEvent& e) { on_expose(e, nullptr); });
}

void Switch::set_on(bool value)
{
    if (on == value) {
        return;
    }
    on = value;
    redraw();
}

void Switch::redraw()
{
    if (is_maped) {
        on_expose(XEvent(), nullptr);
    }
}

void Switch::on_enter_notify(const XEvent& e, void* data)
{
    Button::on_enter_notify(e, data);
    redraw();
}

void Switch::on_leave_notify(const XEvent& e, void* data)
{
    Button::on_leave_notify(e, data);
    redraw();
}

void Switch::on_button_release(const XEvent& e, void*)
{
    // The pointer is grabbed from the press, so no LeaveNotify tells that it
    // was dragged away: the place of the release does. The wheel and the other
    // buttons do not turn a switch.
    const bool inside = e.xbutton.x >= 0 && e.xbutton.x < width &&
                        e.xbutton.y >= 0 && e.xbutton.y < height;
    if (!inside || e.xbutton.button != Button1 || is_disabled) {
        return;
    }
    on = !on;
    redraw();
    if (on_toggle) {
        on_toggle(this, e); // the last: it may destroy the switch
    }
}

void Switch::on_expose(const XEvent&, void*)
{
    const uint8_t state = get_theme_state();
    const auto normal = static_cast<uint8_t>(Style::State::Normal);
    XSetWindowBackground(display, window, get_style().get_bg(state));
    XClearWindow(display, window);

    GC gc = XCreateGC(display, window, 0, nullptr);
    // never higher than half of the width: the knob has to have a way to go
    const int track_height =
            std::max(1, std::min(height - 2 * get_padding(), width / 2));
    const Rect track = {0, (height - track_height) / 2, width, track_height};
    const bool accented = on && !is_disabled;
    XSetForeground(display, gc,
                   accented ? theme.entry.focus_br
                            : get_style().get_fg(is_disabled ? state : normal));
    fill_pill(display, window, gc, track);

    const int gap = std::max(1, track_height / 8);
    const int knob = std::max(1, track_height - 2 * gap);
    const int x = on ? track.width - gap - knob : gap;
    XSetForeground(display, gc, get_style().get_bg(normal));
    XFillArc(display, window, gc, x, track.y + gap, x_dim(knob), x_dim(knob), 0,
             360 * 64);
    XFreeGC(display, gc);
}

} // namespace tiny
