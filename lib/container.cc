#include <X11/cursorfont.h>

#include <cassert>
#include <algorithm>

#include "container.h"

namespace tiny {

uint32_t Position::get_cursor_shape(uint16_t mask)
{
    switch (mask) {
        case Top:
            return XC_top_side;
        case Right:
            return XC_right_side;
        case Bottom:
            return XC_bottom_side;
        case Left:
            return XC_left_side;

        case Top | Right:
            return XC_top_right_corner;
        case Bottom | Right:
            return XC_bottom_right_corner;
        case Top | Left:
            return XC_top_left_corner;
        case Bottom | Left:
            return XC_bottom_left_corner;

            // TODO: Left|Right
            // TODO: Top|Bottom

        default:
            return XC_left_ptr;
    }
}

Container::Container(Widget::Type type_arg, int w, int h, const char* name_arg):
    Widget(type_arg, w, h)
{
    this->name = name_arg;
}

Container::Container(int w, int h, const char* name_arg):
    Container(Widget::Type::Normal, w, h, name_arg)
{}

Container::~Container() = default;

void Container::restyle()
{
    Widget::restyle();
    for (Widget* child : children) {
        child->restyle();
    }
}

void Container::set_style_override(const Style* style)
{
    Widget::set_style_override(style);
    for (Widget* child : children) {
        child->set_style_override(style);
    }
}

void Container::map_all()
{
    Widget::map_all();

    for (auto* w : children) {
        w->map_all();
    }
}

void Container::add(Widget* widget, int x, int y, int gravity)
{
    assert(widget != nullptr);
    if (!is_realized) {
        return error("tiny::Container must be realized");
    }
    if (in_other_window(widget)) {
        return error("tiny::Container: the widget is in another window");
    }
    if (style_override != nullptr) {
        widget->set_style_override(style_override);
    }
    if (!widget->get_realized()) {
        widget->realize(window, x, y);
    } else { // removed, back again
        XMoveWindow(display, widget->get_window(), x, y);
    }
    if (gravity != NorthWestGravity) {
        XSetWindowAttributes attrs;
        attrs.win_gravity = gravity;
        XChangeWindowAttributes(display, widget->get_window(), CWWinGravity,
                                &attrs);
    }
    children.push_back(widget);
}

void Container::remove(Widget* widget)
{
    children.remove(widget);
}

Box::Box(Type type_arg, int w, int h):
    Container(w, h), type(type_arg), start_offset(0)
{
    name = "box";
    if (type_arg == Type::Horizontal) {
        end_offset = w - 1;
    } else { // Type::Vertical
        end_offset = h - 1;
    }
}

Box::~Box() = default;

void Box::resize(int w, int h)
{
    if (type == Type::Horizontal) {
        end_offset += w - this->width;
    } else { // Type::Vertical
        end_offset += h - this->height;
    }
    Container::resize(w, h);
}

void Box::push_start(Widget* widget, int x_spacing, int y_spacing, int gravity)
{
    if (is_realized && in_other_window(widget)) { // it takes no place
        return error("tiny::Container: the widget is in another window");
    }
    offsets.push_back({widget, {true, x_spacing, y_spacing}});
    if (type == Type::Horizontal) {
        add(widget, start_offset + x_spacing, y_spacing,
            (gravity == AutoGravity ? NorthWestGravity : gravity));
        start_offset += x_spacing + widget->get_width();
    } else { // Type::Vertical
        add(widget, x_spacing, start_offset + y_spacing,
            (gravity == AutoGravity ? NorthWestGravity : gravity));
        start_offset += y_spacing + widget->get_height();
    }
}

void Box::push_back(Widget* widget, int x_spacing, int y_spacing, int gravity)
{
    if (is_realized && in_other_window(widget)) { // it takes no place
        return error("tiny::Container: the widget is in another window");
    }
    offsets.push_back({widget, {false, x_spacing, y_spacing}});
    if (type == Type::Horizontal) {
        end_offset -= x_spacing + widget->get_width();
        add(widget, end_offset, y_spacing,
            (gravity == AutoGravity ? SouthEastGravity : gravity));
    } else { // Type::Vertical
        end_offset -= y_spacing + widget->get_height();
        add(widget, x_spacing, end_offset,
            (gravity == AutoGravity ? SouthEastGravity : gravity));
    }
}

void Box::remove(Widget* widget)
{
    const auto it = std::find_if(
            offsets.begin(), offsets.end(),
            [widget](const auto& pushed) { return pushed.first == widget; });

    Container::remove(widget);

    if (it == offsets.end()) {
        return; // not pushed by push_start / push_back
    }

    if (type == Type::Horizontal) {
        if (it->second.start) {
            start_offset -= (it->second.x + widget->get_width());
            offsets.erase(it);
            int offset = 0;
            for (auto ch : offsets) {
                if (ch.second.start) {
                    XMoveWindow(display, ch.first->get_window(),
                                offset + ch.second.x, ch.second.y);
                    offset += ch.second.x + ch.first->get_width();
                }
            }
        } else { // end_offset
            end_offset += (it->second.x + widget->get_width());
            offsets.erase(it);
            int offset = width - 1;
            for (auto ch : offsets) {
                if (!ch.second.start) {
                    offset -= ch.second.x + ch.first->get_width();
                    XMoveWindow(display, ch.first->get_window(), offset,
                                ch.second.y);
                }
            }
        }
    } else {
        TINY_LOG("Not implemented yet");
        offsets.erase(it);
    }
}

ClickCatcher::ClickCatcher(): Widget(Type::Input, 1, 1)
{
    name = "click_catcher";
}

ClickCatcher::~ClickCatcher()
{
    if (event_done) {
        disconnect(ButtonPress);
    }
}

void ClickCatcher::set_events(long mask)
{
    Widget::set_events(ButtonPressMask | mask);

    connect(ButtonPress, [this](const XEvent& e) { on_press(this, e); });
}

Popover::Popover(Box::Type type_arg, int w, int h): Box(type_arg, w, h)
{
    name = "popover";
    catcher.on_press.connect([this](const XEvent& e) {
        if (e.xbutton.button <= Button3) {
            unmap();
        } else { // the wheel does not close it
            on_wheel_outside(e.xbutton);
        }
    });
}

Popover::Popover(int w, int h): Popover(Box::Type::Vertical, w, h) {}

Popover::~Popover()
{
    if (event_done) {
        disconnect(FocusOut);
    }
}

void Popover::realize(::Window root, int x, int y)
{
    Box::realize(root, x, y);
    XSetWindowAttributes attrs;
    attrs.override_redirect = true;

    XChangeWindowAttributes(display, window, CWOverrideRedirect, &attrs);

    catcher.realize(root, 0, 0);
    XChangeWindowAttributes(display, catcher.get_window(), CWOverrideRedirect,
                            &attrs);
}

void Popover::unmap()
{
    catcher.unmap();
    Box::unmap();
}

void Popover::set_events(long mask)
{
    connect(FocusOut, [this](const XEvent& e) { on_focus_out(e, nullptr); });

    Box::set_events(mask | FocusChangeMask);
}

void Popover::popup(int x, int y)
{
    // the click that closed it by taking the focus must not open it again;
    // the clock does not jump with a change of the time of the day
    using namespace std::chrono_literals;
    if (closed_at && std::chrono::steady_clock::now() - *closed_at < 200ms) {
        return;
    }

    // TODO: shift x to could show on root
    // TODO: shift y to could show on root

    x -= width / 2; // center the popover under x

    XWindowAttributes root_attrs;
    if (is_realized && XGetWindowAttributes(display, parent, &root_attrs)) {
        catcher.resize(root_attrs.width, root_attrs.height);
        catcher.map();
        XRaiseWindow(display, catcher.get_window());
    }
    XMoveWindow(display, window, x, y);
    map_all();
    XRaiseWindow(display, window); // over the catcher
    XSetInputFocus(display, window, RevertToPointerRoot, CurrentTime);
}

void Popover::popup(const XButtonEvent& be)
{
    popup(be.x_root, be.y_root);
}

static XErrorHandler previous_handler = nullptr;

// Only the destroyed window is ignored, other errors go to the old handler.
static int ignore_bad_window(::Display* display, XErrorEvent* error)
{
    if (error->error_code == BadWindow) {
        return 0;
    }
    return previous_handler != nullptr ? previous_handler(display, error) : 0;
}

bool Popover::has_focus_inside() const
{
    ::Window focus = None;
    int revert;
    XGetInputFocus(display, &focus, &revert);

    // the focus window can be destroyed under our hands (BadWindow)
    previous_handler = XSetErrorHandler(ignore_bad_window);
    const bool inside = is_inside(focus);
    XSync(display, False);
    XSetErrorHandler(previous_handler);
    return inside;
}

bool Popover::is_nested(::Window focus) const
{
    return std::any_of(nested.begin(), nested.end(), [focus](const Popover* p) {
        return p->window == focus;
    });
}

bool Popover::is_inside(::Window focus) const
{
    // The focus moves between the popover and its children (e.g. an entry)
    // and, while a shortcut key is held, the pointer window gets FocusOut
    // too. Only a focus outside of the popover closes it.
    while (focus > PointerRoot) {
        if (focus == window || is_nested(focus)) {
            return true;
        }
        ::Window root;
        ::Window up;
        ::Window* below;
        unsigned int count;
        if (!XQueryTree(display, focus, &root, &up, &below, &count)) {
            return false;
        }
        if (below) {
            XFree(below);
        }
        focus = up;
    }
    return false;
}

void Popover::on_focus_out(const XEvent&, void*)
{
    if (has_focus_inside()) {
        return;
    }

    closed_at = std::chrono::steady_clock::now();
    unmap();
}

} // namespace tiny
