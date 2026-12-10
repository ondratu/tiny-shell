#include <algorithm>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include <X11/cursorfont.h>

#include <gtest/gtest.h>

#include "container.h"
#include "helpers.h"
#include "display.h"
#include "object.h"

class BoxTest : public ::testing::Test {
  protected:
    void realize(tiny::Box& box)
    {
        box.realize(XDefaultRootWindow(tiny::get_display()), 0, 0);
    }
};

TEST_F(BoxTest, initial_offsets_horizontal)
{
    const tiny::Box box(tiny::Box::Type::Horizontal, 200, 50);

    EXPECT_EQ(box.get_start_offset(), 0u);
    EXPECT_EQ(box.get_end_offset(), 199u);
}

TEST_F(BoxTest, initial_offsets_vertical)
{
    const tiny::Box box(tiny::Box::Type::Vertical, 200, 50);

    EXPECT_EQ(box.get_start_offset(), 0u);
    EXPECT_EQ(box.get_end_offset(), 49u);
}

TEST_F(BoxTest, push_start_horizontal_moves_start_offset)
{
    tiny::Box box(tiny::Box::Type::Horizontal, 200, 50);
    realize(box);
    tiny::Widget a(20, 10);
    tiny::Widget b(30, 10);

    box.push_start(&a, 5);
    EXPECT_EQ(box.get_start_offset(), 25u);

    box.push_start(&b, 5);
    EXPECT_EQ(box.get_start_offset(), 60u);
}

TEST_F(BoxTest, push_start_vertical_moves_start_offset)
{
    tiny::Box box(tiny::Box::Type::Vertical, 200, 100);
    realize(box);
    tiny::Widget a(20, 10);
    tiny::Widget b(30, 15);

    box.push_start(&a, 0, 2);
    EXPECT_EQ(box.get_start_offset(), 12u);

    box.push_start(&b, 0, 3);
    EXPECT_EQ(box.get_start_offset(), 30u);
}

TEST_F(BoxTest, push_back_horizontal_moves_end_offset)
{
    tiny::Box box(tiny::Box::Type::Horizontal, 200, 50);
    realize(box);
    tiny::Widget a(20, 10);

    box.push_back(&a, 5);
    EXPECT_EQ(box.get_end_offset(), 199u - 25u);
}

TEST_F(BoxTest, push_without_realize_does_not_move_widget)
{
    tiny::Box box(tiny::Box::Type::Horizontal, 200, 50);
    tiny::Widget a(20, 10);

    box.push_start(&a);
    EXPECT_FALSE(a.get_realized());
}

TEST_F(BoxTest, a_widget_of_another_window_takes_no_place)
{
    tiny::Box box(tiny::Box::Type::Horizontal, 200, 50);
    realize(box);
    tiny::Box other(tiny::Box::Type::Horizontal, 200, 50);
    realize(other);
    tiny::Widget a(20, 10);
    other.push_start(&a);

    ::testing::internal::CaptureStderr();
    box.push_start(&a, 5);
    box.push_back(&a, 5);
    const std::string out = ::testing::internal::GetCapturedStderr();

    EXPECT_NE(out.find("in another window"), std::string::npos);
    EXPECT_EQ(box.get_start_offset(), 0u);
    EXPECT_EQ(box.get_end_offset(), 199u);
    box.remove(&a); // nothing to take away, the offsets stay
    EXPECT_EQ(box.get_start_offset(), 0u);
    EXPECT_EQ(other.get_start_offset(), 20u);
}

TEST_F(BoxTest, remove_start_widget_restores_start_offset)
{
    tiny::Box box(tiny::Box::Type::Horizontal, 200, 50);
    realize(box);
    tiny::Widget a(20, 10);
    tiny::Widget b(30, 10);
    box.push_start(&a, 5);
    box.push_start(&b, 5);

    box.remove(&a);

    EXPECT_EQ(box.get_start_offset(), 35u);
}

TEST_F(BoxTest, remove_end_widget_restores_end_offset)
{
    tiny::Box box(tiny::Box::Type::Horizontal, 200, 50);
    realize(box);
    tiny::Widget a(20, 10);
    box.push_back(&a, 5);

    box.remove(&a);

    EXPECT_EQ(box.get_end_offset(), 199u);
}

TEST_F(BoxTest, remove_end_widget_keeps_the_order_of_the_others)
{
    tiny::Box box(tiny::Box::Type::Horizontal, 200, 50);
    realize(box);
    std::vector<std::unique_ptr<tiny::Widget>> pushed;
    for (int i = 0; i < 4; ++i) {
        pushed.push_back(std::make_unique<tiny::Widget>(20, 10));
        box.push_back(pushed.back().get());
    }

    box.remove(pushed[1].get()); // the second from the right

    // The first stays at the right edge, the next ones follow to the left
    // (the order is the one of the pushes, not of the addresses).
    EXPECT_EQ(attributes_of(*pushed[0]).x, 199 - 20);
    EXPECT_EQ(attributes_of(*pushed[2]).x, 199 - 40);
    EXPECT_EQ(attributes_of(*pushed[3]).x, 199 - 60);
}

TEST_F(BoxTest, remove_start_widget_keeps_the_order_of_the_others)
{
    tiny::Box box(tiny::Box::Type::Horizontal, 200, 50);
    realize(box);
    std::vector<std::unique_ptr<tiny::Widget>> pushed;
    for (int i = 0; i < 4; ++i) {
        pushed.push_back(std::make_unique<tiny::Widget>(20, 10));
        box.push_start(pushed.back().get());
    }

    box.remove(pushed[1].get());

    EXPECT_EQ(attributes_of(*pushed[0]).x, 0);
    EXPECT_EQ(attributes_of(*pushed[2]).x, 20);
    EXPECT_EQ(attributes_of(*pushed[3]).x, 40);
}

TEST_F(BoxTest, resize_horizontal_shifts_end_offset)
{
    tiny::Box box(tiny::Box::Type::Horizontal, 200, 50);
    realize(box);

    box.resize(250, 50);

    EXPECT_EQ(box.get_end_offset(), 249u);
}

TEST(PositionTest, cursor_shape_for_edges)
{
    EXPECT_EQ(tiny::Position::get_cursor_shape(tiny::Position::Top),
              static_cast<uint32_t>(XC_top_side));
    EXPECT_EQ(tiny::Position::get_cursor_shape(0),
              static_cast<uint32_t>(XC_left_ptr));
}

TEST(PositionTest, cursor_shape_for_all_sides_and_corners)
{
    using tiny::Position;
    const struct {
        uint16_t mask;
        uint32_t shape;
    } cases[] = {
            {Position::Top, XC_top_side},
            {Position::Right, XC_right_side},
            {Position::Bottom, XC_bottom_side},
            {Position::Left, XC_left_side},
            {Position::Top | Position::Right, XC_top_right_corner},
            {Position::Bottom | Position::Right, XC_bottom_right_corner},
            {Position::Top | Position::Left, XC_top_left_corner},
            {Position::Bottom | Position::Left, XC_bottom_left_corner},
            {Position::Left | Position::Right,
             XC_left_ptr}, // not implemented yet
            {Position::Top | Position::Bottom,
             XC_left_ptr}, // not implemented yet
    };

    for (auto c : cases) {
        EXPECT_EQ(Position::get_cursor_shape(c.mask), c.shape)
                << "mask " << c.mask;
    }
}

// ---- Container ----

static XWindowAttributes attributes_of(tiny::Widget& w)
{
    XSync(tiny::get_display(), False);
    XWindowAttributes attrs;
    XGetWindowAttributes(tiny::get_display(), w.get_window(), &attrs);
    return attrs;
}

class ContainerTest : public ::testing::Test {
  protected:
    ::Window root() const { return XDefaultRootWindow(tiny::get_display()); }
};

TEST_F(ContainerTest, add_realizes_child_inside_container)
{
    tiny::Container c(200, 100);
    c.realize(root(), 0, 0);
    tiny::Widget child(20, 10);

    c.add(&child, 7, 9);

    EXPECT_TRUE(child.get_realized());
    EXPECT_EQ(child.get_parent_window(), c.get_window());
    const XWindowAttributes attrs = attributes_of(child);
    EXPECT_EQ(attrs.x, 7);
    EXPECT_EQ(attrs.y, 9);
}

TEST_F(ContainerTest, add_sets_gravity)
{
    tiny::Container c(200, 100);
    c.realize(root(), 0, 0);
    tiny::Widget child(20, 10);

    c.add(&child, 0, 0, SouthEastGravity);

    EXPECT_EQ(attributes_of(child).win_gravity, SouthEastGravity);
}

TEST_F(ContainerTest, add_to_unrealized_container_reports_error)
{
    tiny::Container c(200, 100);
    tiny::Widget child(20, 10);

    ::testing::internal::CaptureStderr();
    c.add(&child);
    const std::string out = ::testing::internal::GetCapturedStderr();

    EXPECT_NE(out.find("must be realized"), std::string::npos);
    EXPECT_FALSE(child.get_realized());
}

TEST_F(ContainerTest, map_all_maps_container_and_children)
{
    tiny::Container c(200, 100);
    c.realize(root(), 0, 0);
    tiny::Widget a(20, 10);
    tiny::Widget b(20, 10);
    c.add(&a);
    c.add(&b);

    c.map_all();

    EXPECT_TRUE(c.get_maped());
    EXPECT_TRUE(a.get_maped());
    EXPECT_TRUE(b.get_maped());
}

TEST_F(ContainerTest, removed_child_is_not_mapped_by_map_all)
{
    tiny::Container c(200, 100);
    c.realize(root(), 0, 0);
    tiny::Widget a(20, 10);
    tiny::Widget b(20, 10);
    c.add(&a);
    c.add(&b);

    c.remove(&a);
    c.map_all();

    EXPECT_FALSE(a.get_maped());
    EXPECT_TRUE(b.get_maped());
}

TEST_F(ContainerTest, a_removed_child_can_be_added_again)
{
    tiny::Container c(200, 100);
    c.realize(root(), 0, 0);
    tiny::Widget a(20, 10);
    c.add(&a, 1, 2);
    const ::Window window = a.get_window();
    c.remove(&a);

    c.add(&a, 30, 40);
    c.map_all();

    EXPECT_EQ(a.get_window(), window); // not made again
    const XWindowAttributes attrs = attributes_of(a);
    EXPECT_EQ(attrs.x, 30);
    EXPECT_EQ(attrs.y, 40);
    EXPECT_TRUE(a.get_maped());
}

TEST_F(ContainerTest, a_child_of_another_window_is_refused)
{
    tiny::Container c(200, 100);
    c.realize(root(), 0, 0);
    tiny::Container other(200, 100);
    other.realize(root(), 0, 0);
    tiny::Widget a(20, 10);
    other.add(&a);

    ::testing::internal::CaptureStderr();
    c.add(&a);
    const std::string out = ::testing::internal::GetCapturedStderr();

    EXPECT_NE(out.find("in another window"), std::string::npos);
    c.map_all();
    EXPECT_FALSE(a.get_maped());
}

TEST_F(ContainerTest, delete_through_base_pointer)
{
    tiny::Widget* c = new tiny::Container(200, 100);
    c->realize(root(), 0, 0);

    delete c;
}

// ---- Box positions ----

TEST_F(BoxTest, push_start_places_widgets_one_after_another)
{
    tiny::Box box(tiny::Box::Type::Horizontal, 200, 50);
    realize(box);
    tiny::Widget a(20, 10);
    tiny::Widget b(30, 10);

    box.push_start(&a, 5, 1);
    box.push_start(&b, 5, 1);

    EXPECT_EQ(attributes_of(a).x, 5);
    EXPECT_EQ(attributes_of(a).y, 1);
    EXPECT_EQ(attributes_of(b).x, 30);
}

TEST_F(BoxTest, push_back_places_widgets_from_the_end)
{
    tiny::Box box(tiny::Box::Type::Horizontal, 200, 50);
    realize(box);
    tiny::Widget a(20, 10);
    tiny::Widget b(30, 10);

    box.push_back(&a, 5);
    box.push_back(&b, 5);

    EXPECT_EQ(attributes_of(a).x, 174);
    EXPECT_EQ(attributes_of(b).x, 139);
}

TEST_F(BoxTest, push_back_vertical_moves_end_offset_and_places_widget)
{
    tiny::Box box(tiny::Box::Type::Vertical, 100, 100);
    realize(box);
    tiny::Widget a(20, 10);

    box.push_back(&a, 3, 2);

    EXPECT_EQ(box.get_end_offset(), 99u - 12u);
    EXPECT_EQ(attributes_of(a).x, 3);
    EXPECT_EQ(attributes_of(a).y, 87);
}

TEST_F(BoxTest, resize_vertical_shifts_end_offset)
{
    tiny::Box box(tiny::Box::Type::Vertical, 100, 100);
    realize(box);

    box.resize(100, 150);

    EXPECT_EQ(box.get_end_offset(), 149u);
}

TEST_F(BoxTest, remove_start_widget_moves_following_widgets_back)
{
    tiny::Box box(tiny::Box::Type::Horizontal, 200, 50);
    realize(box);
    tiny::Widget a(20, 10);
    tiny::Widget b(30, 10);
    box.push_start(&a, 5);
    box.push_start(&b, 5);

    box.remove(&a);

    EXPECT_EQ(box.get_start_offset(), 35u);
    EXPECT_EQ(attributes_of(b).x, 5);
}

TEST_F(BoxTest, remove_end_widget_moves_remaining_end_widgets)
{
    tiny::Box box(tiny::Box::Type::Horizontal, 200, 50);
    realize(box);
    tiny::Widget a(20, 10);
    tiny::Widget b(30, 10);
    box.push_back(&a, 5);
    box.push_back(&b, 5);

    box.remove(&a);

    EXPECT_EQ(box.get_end_offset(), 164u);
    EXPECT_EQ(attributes_of(b).x, 164);
}

TEST_F(BoxTest, remove_unknown_widget_changes_nothing)
{
    tiny::Box box(tiny::Box::Type::Horizontal, 200, 50);
    realize(box);
    tiny::Widget a(20, 10);
    tiny::Widget stranger(20, 10);
    box.push_start(&a, 5);

    box.remove(&stranger);

    EXPECT_EQ(box.get_start_offset(), 25u);
    EXPECT_EQ(attributes_of(a).x, 5);
}

TEST_F(BoxTest, remove_from_vertical_box_is_quiet_in_a_normal_build)
{
    tiny::Box box(tiny::Box::Type::Vertical, 100, 100);
    realize(box);
    tiny::Widget a(20, 10);
    box.push_start(&a);

    ::testing::internal::CaptureStderr();
    box.remove(&a);
    const std::string out = ::testing::internal::GetCapturedStderr();

#ifdef TINY_DEBUG
    EXPECT_NE(out.find("Not implemented yet"), std::string::npos);
#else
    EXPECT_TRUE(out.empty());
#endif
}

TEST_F(BoxTest, delete_through_base_pointer)
{
    const tiny::Container* box =
            new tiny::Box(tiny::Box::Type::Vertical, 10, 10);

    delete box;
}

// ---- Popover ----

class PopoverTest : public ::testing::Test {
  protected:
    ::Window root() const { return XDefaultRootWindow(tiny::get_display()); }

    // The focus goes to a window outside of the popover
    void focus_out(tiny::Popover& p)
    {
        XSetInputFocus(tiny::get_display(), PointerRoot, RevertToNone,
                       CurrentTime);
        send_focus_out(p);
    }

    void send_focus_out(tiny::Popover& p)
    {
        XEvent e = {};
        e.type = FocusOut;
        tiny::handlers.call_handler({FocusOut, p.get_window()}, e);
    }
};

namespace {

int ignore_x_error_for_test(::Display*, XErrorEvent*)
{
    return 0;
}

} // namespace

TEST_F(PopoverTest, focus_check_leaves_the_error_handler_as_it_was)
{
    tiny::Popover p(100, 50);
    p.realize(root(), 0, 0);
    const XErrorHandler previous = XSetErrorHandler(ignore_x_error_for_test);

    focus_out(p);

    EXPECT_EQ(XSetErrorHandler(previous), &ignore_x_error_for_test);
}

TEST_F(PopoverTest, default_popover_is_vertical)
{
    const tiny::Popover p(100, 50);

    EXPECT_EQ(p.get_type(), tiny::Box::Type::Vertical);
}

TEST_F(PopoverTest, realize_sets_override_redirect)
{
    tiny::Popover p(tiny::Box::Type::Horizontal, 100, 50);

    p.realize(root(), 0, 0);

    EXPECT_TRUE(attributes_of(p).override_redirect);
}

TEST_F(PopoverTest, popup_centers_under_x_and_maps)
{
    tiny::Popover p(200, 100);
    p.realize(root(), 0, 0);

    p.popup(300, 50);

    EXPECT_TRUE(p.get_maped());
    const XWindowAttributes attrs = attributes_of(p);
    EXPECT_EQ(attrs.x, 200);
    EXPECT_EQ(attrs.y, 50);
    EXPECT_EQ(attrs.map_state, IsViewable);

    ::Window focus;
    int revert;
    XGetInputFocus(tiny::get_display(), &focus, &revert);
    EXPECT_EQ(focus, p.get_window());
}

TEST_F(PopoverTest, popup_from_button_event_uses_root_coordinates)
{
    tiny::Popover p(200, 100);
    p.realize(root(), 0, 0);
    XButtonEvent be = {};
    be.x_root = 400;
    be.y_root = 70;
    be.x = 3;
    be.y = 4;

    p.popup(be);

    const XWindowAttributes attrs = attributes_of(p);
    EXPECT_EQ(attrs.x, 300);
    EXPECT_EQ(attrs.y, 70);
}

namespace {

XWindowAttributes window_attributes(::Window w)
{
    XWindowAttributes attrs = {};
    XGetWindowAttributes(tiny::get_display(), w, &attrs);
    return attrs;
}

// The windows on the root, the lowest first
std::vector<::Window> root_children()
{
    ::Window root_return;
    ::Window parent;
    ::Window* kids = nullptr;
    unsigned int count = 0;
    XSync(tiny::get_display(), False);
    XQueryTree(tiny::get_display(), XDefaultRootWindow(tiny::get_display()),
               &root_return, &parent, &kids, &count);
    std::vector<::Window> out(kids, kids + count);
    if (kids) {
        XFree(kids);
    }
    return out;
}

// The window that catches the clicks outside is right under the popover
::Window catcher_of(const tiny::Popover& p)
{
    const std::vector<::Window> stack = root_children();
    const auto it = std::find(stack.begin(), stack.end(), p.get_window());
    return it == stack.begin() || it == stack.end() ? None : *(it - 1);
}

void press(::Window w, unsigned int button = Button1)
{
    XEvent e = {};
    e.type = ButtonPress;
    e.xbutton.button = button;
    tiny::handlers.call_handler({ButtonPress, w}, e);
    XSync(tiny::get_display(), False);
}

} // namespace

TEST_F(PopoverTest, popup_puts_a_window_that_sees_clicks_under_the_popover)
{
    tiny::Popover p(200, 100);
    p.realize(root(), 0, 0);

    p.popup(300, 50);

    const ::Window catcher = catcher_of(p);
    ASSERT_NE(catcher, None);
    const XWindowAttributes attrs = window_attributes(catcher);
    const XWindowAttributes screen = window_attributes(root());
    EXPECT_EQ(attrs.map_state, IsViewable);
    EXPECT_EQ(attrs.c_class, InputOnly);
    EXPECT_TRUE(attrs.override_redirect);
    EXPECT_EQ(attrs.width, screen.width);
    EXPECT_EQ(attrs.height, screen.height);
}

TEST_F(PopoverTest, a_click_outside_closes_the_popover)
{
    tiny::Popover p(200, 100);
    p.realize(root(), 0, 0);
    p.popup(300, 50);
    const ::Window catcher = catcher_of(p);
    ASSERT_NE(catcher, None);

    press(catcher);

    EXPECT_FALSE(p.get_maped());
    EXPECT_EQ(attributes_of(p).map_state, IsUnmapped);
    EXPECT_EQ(window_attributes(catcher).map_state, IsUnmapped);
}

TEST_F(PopoverTest, the_wheel_outside_does_not_close_the_popover)
{
    tiny::Popover p(200, 100);
    p.realize(root(), 0, 0);
    p.popup(300, 50);

    press(catcher_of(p), Button4);
    press(catcher_of(p), Button5);
    EXPECT_TRUE(p.get_maped());

    press(catcher_of(p), Button3); // the right button does
    EXPECT_FALSE(p.get_maped());
}

TEST_F(PopoverTest, a_click_outside_does_not_block_the_next_popup)
{
    tiny::Popover p(200, 100);
    p.realize(root(), 0, 0);
    p.popup(300, 50);
    press(catcher_of(p));

    p.popup(300, 50);

    EXPECT_TRUE(p.get_maped());
    EXPECT_EQ(window_attributes(catcher_of(p)).map_state, IsViewable);
}

TEST_F(PopoverTest, focus_out_hides_the_catcher_too)
{
    tiny::Popover p(200, 100);
    p.realize(root(), 0, 0);
    p.popup(300, 50);
    const ::Window catcher = catcher_of(p);

    focus_out(p);

    EXPECT_EQ(window_attributes(catcher).map_state, IsUnmapped);
}

TEST_F(PopoverTest, the_catcher_is_gone_with_the_popover)
{
    ::Window catcher = None;
    {
        tiny::Popover p(200, 100);
        p.realize(root(), 0, 0);
        p.popup(300, 50);
        catcher = catcher_of(p);
        ASSERT_NE(catcher, None);
    }

    const std::vector<::Window> stack = root_children();
    EXPECT_EQ(std::find(stack.begin(), stack.end(), catcher), stack.end());
}

TEST_F(PopoverTest, focus_out_unmaps_popover)
{
    tiny::Popover p(200, 100);
    p.realize(root(), 0, 0);
    p.popup(300, 50);

    focus_out(p);

    EXPECT_FALSE(p.get_maped());
}

TEST_F(PopoverTest, a_click_that_took_the_focus_does_not_open_it_again_at_once)
{
    tiny::Popover p(200, 100);
    p.realize(root(), 0, 0);
    p.popup(300, 50);
    focus_out(p);

    p.popup(300, 50); // the same click

    EXPECT_FALSE(p.get_maped());
}

TEST_F(PopoverTest, it_opens_again_after_the_delay)
{
    tiny::Popover p(200, 100);
    p.realize(root(), 0, 0);
    p.popup(300, 50);
    focus_out(p);

    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    p.popup(300, 50);

    EXPECT_TRUE(p.get_maped());
}

TEST_F(PopoverTest, a_popover_that_was_never_closed_by_the_focus_opens_at_once)
{
    tiny::Popover p(200, 100);
    p.realize(root(), 0, 0);

    p.popup(300, 50);

    EXPECT_TRUE(p.get_maped());
}

TEST_F(PopoverTest, focus_out_to_a_nested_popover_keeps_the_popover)
{
    tiny::Popover p(200, 100);
    tiny::Popover sub(100, 50);
    p.realize(root(), 0, 0);
    sub.realize(root(), 0, 0);
    p.add_nested(&sub);
    p.popup(300, 50);
    sub.popup(500, 50); // takes the focus

    send_focus_out(p);

    EXPECT_TRUE(p.get_maped());
}

TEST_F(PopoverTest, focus_out_to_a_popover_that_is_not_nested_closes_it)
{
    tiny::Popover p(200, 100);
    tiny::Popover other(100, 50);
    p.realize(root(), 0, 0);
    other.realize(root(), 0, 0);
    p.popup(300, 50);
    other.popup(500, 50);

    send_focus_out(p);

    EXPECT_FALSE(p.get_maped());
}

TEST_F(PopoverTest, focus_out_to_a_child_keeps_the_popover)
{
    tiny::Popover p(200, 100);
    p.realize(root(), 0, 0);
    tiny::Widget child(50, 20);
    p.push_start(&child);
    p.popup(300, 50);
    XSetInputFocus(tiny::get_display(), child.get_window(), RevertToNone,
                   CurrentTime);

    send_focus_out(p); // e.g. caused by the grab of the shortcut key

    EXPECT_TRUE(p.get_maped());
}

TEST_F(PopoverTest, focus_out_to_a_grandchild_keeps_the_popover)
{
    tiny::Popover p(200, 100);
    p.realize(root(), 0, 0);
    tiny::Container inner(100, 50);
    p.push_start(&inner);
    tiny::Widget child(50, 20);
    inner.add(&child);
    p.popup(300, 50);
    XSetInputFocus(tiny::get_display(), child.get_window(), RevertToNone,
                   CurrentTime);

    send_focus_out(p);

    EXPECT_TRUE(p.get_maped());
}

TEST_F(PopoverTest, focus_out_with_the_focus_in_the_popover_keeps_it)
{
    tiny::Popover p(200, 100);
    p.realize(root(), 0, 0);
    p.popup(300, 50);
    XSetInputFocus(tiny::get_display(), p.get_window(), RevertToNone,
                   CurrentTime);

    send_focus_out(p);

    EXPECT_TRUE(p.get_maped());
}

TEST_F(PopoverTest, popup_right_after_focus_out_is_ignored)
{
    tiny::Popover p(200, 100);
    p.realize(root(), 0, 0);
    p.popup(300, 50);
    focus_out(p);

    p.popup(300, 50); // click on the button that just closed the popover

    EXPECT_FALSE(p.get_maped());
}

TEST_F(PopoverTest, popup_works_again_after_timeout)
{
    tiny::Popover p(200, 100);
    p.realize(root(), 0, 0);
    p.popup(300, 50);
    focus_out(p);

    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    p.popup(300, 50);

    EXPECT_TRUE(p.get_maped());
}

TEST_F(PopoverTest, destructor_disconnects_focus_handler)
{
    ::Window window;
    {
        tiny::Popover p(200, 100);
        p.realize(root(), 0, 0);
        window = p.get_window();
        EXPECT_EQ(tiny::handlers.count({FocusOut, window}), 1u);
    }

    EXPECT_EQ(tiny::handlers.count({FocusOut, window}), 0u);
}

TEST_F(PopoverTest, delete_through_base_pointer)
{
    tiny::Box* p = new tiny::Popover(200, 100);
    p->realize(root(), 0, 0);

    delete p;
}
