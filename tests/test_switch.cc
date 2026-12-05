#include "helpers.h"

#include "switch.h"

namespace {

class SwitchTest : public ::testing::Test {
  protected:
    SwitchTest()
    {
        control.realize(root_window(), 0, 0);
        control.map();
    }

    static void release(const tiny::Switch& on, unsigned int button, int x,
                        int y)
    {
        XEvent e = make_event(ButtonRelease);
        e.xbutton.button = button;
        e.xbutton.x = x;
        e.xbutton.y = y;
        send(on.get_window(), e);
    }

    void click(unsigned int button = Button1) const
    {
        release(control, button, 10, 10);
    }

    //! The picture after the switch was drawn
    Image shown()
    {
        send(control, Expose);
        return {control.get_window(), control.get_width(),
                control.get_height()};
    }

    static uint32_t color(uint8_t state)
    {
        return tiny::theme.widget.get_bg(state);
    }

    tiny::Switch control{48, 24};
};

constexpr auto normal = static_cast<uint8_t>(tiny::Style::State::Normal);

} // namespace

TEST_F(SwitchTest, a_click_turns_it_over_and_tells)
{
    Recorder toggled;
    control.on_toggle.connect(toggled.slot());
    EXPECT_FALSE(control.is_on());
    click();
    EXPECT_TRUE(control.is_on());
    EXPECT_EQ(toggled.calls, 1);
    EXPECT_EQ(toggled.last_owner, &control);
    click();
    EXPECT_FALSE(control.is_on());
    EXPECT_EQ(toggled.calls, 2);
}

TEST_F(SwitchTest, only_the_left_button_released_inside_turns_it)
{
    Recorder toggled;
    control.on_toggle.connect(toggled.slot());
    click(Button3);
    click(Button4);
    // dragged away while pressed: the grab brings the release from outside
    for (const auto& [x, y] :
         {std::pair<int, int>{-1, 5}, {48, 5}, {5, -1}, {5, 24}}) {
        release(control, Button1, x, y);
    }
    EXPECT_FALSE(control.is_on());
    EXPECT_EQ(toggled.calls, 0);
}

TEST_F(SwitchTest, the_signal_may_destroy_it)
{
    auto* own = new tiny::Switch(48, 24);
    own->realize(root_window(), 0, 0);
    own->on_toggle.connect([own](const XEvent&) { delete own; });
    release(*own, Button1, 1, 1);
}

TEST_F(SwitchTest, a_disabled_one_does_not_turn_and_has_no_accent)
{
    class Disabled : public tiny::Switch {
      public:
        Disabled(): tiny::Switch(48, 24) { is_disabled = true; }
    } disabled;
    disabled.realize(root_window(), 0, 0);
    disabled.map();
    release(disabled, Button1, 10, 10);
    EXPECT_FALSE(disabled.is_on());
    disabled.set_on(true);
    send(disabled, Expose);
    const Image on(disabled.get_window(), 48, 24);
    EXPECT_NE(on.at(12, 12), tiny::theme.entry.focus_br);
}

TEST_F(SwitchTest, the_knob_moves_also_in_a_narrow_one)
{
    tiny::Switch narrow(16, 24);
    narrow.realize(root_window(), 0, 0);
    narrow.map();
    send(narrow, Expose);
    const Image off(narrow.get_window(), 16, 24);
    narrow.set_on(true);
    const Image on(narrow.get_window(), 16, 24);
    EXPECT_EQ(off.at(3, 12), color(normal));
    EXPECT_NE(off.at(12, 12), color(normal));
    EXPECT_EQ(on.at(12, 12), color(normal));
    EXPECT_NE(on.at(3, 12), color(normal));
}

TEST_F(SwitchTest, the_program_turns_it_without_a_signal)
{
    Recorder toggled;
    control.on_toggle.connect(toggled.slot());
    control.set_on(true);
    control.set_on(true);
    EXPECT_TRUE(control.is_on());
    EXPECT_EQ(toggled.calls, 0);
}

TEST_F(SwitchTest, the_knob_and_the_color_show_the_state)
{
    const Image off = shown();
    // the knob is a hole of the color of the background, at the left when off
    EXPECT_EQ(off.at(12, 12), color(normal));
    EXPECT_EQ(off.at(36, 12), tiny::theme.widget.get_fg(normal));
    control.set_on(true);
    const Image on = shown();
    EXPECT_EQ(on.at(36, 12), color(normal));
    EXPECT_EQ(on.at(12, 12), tiny::theme.entry.focus_br);
}

TEST_F(SwitchTest, the_pointer_over_it_changes_the_background)
{
    send(control, EnterNotify);
    send(control, LeaveNotify);
    const Image away = shown();
    send(control, EnterNotify);
    const Image over = shown();
    EXPECT_FALSE(away == over);
}

TEST_F(SwitchTest, it_can_be_turned_before_it_is_shown)
{
    tiny::Switch hidden(48, 24);
    hidden.set_on(true);
    EXPECT_TRUE(hidden.is_on());
}
