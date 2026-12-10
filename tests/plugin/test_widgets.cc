#include <gtest/gtest.h>

#include "contrast.h"
#include "helpers.h"
#include "wm_helpers.h"
#include "plugin/widgets.h"

using namespace tiny::plugin;

namespace {

int chars(const std::string& text)
{
    return static_cast<int>(text.size()) * 8;
}

int big_chars(const std::string& text)
{
    return static_cast<int>(text.size()) * 20;
}

PopupLayout layout_of(const PopupContent& content, int limit = 1000)
{
    return popup_layout(content, 16, 18, 36, limit, chars, big_chars);
}

} // namespace

TEST(Muted, stays_readable_on_the_light_and_dark_popups)
{
    // the panel and the widgets, light and dark: text color, background
    const uint32_t pairs[][2] = {{0x2E3436, 0xF6F5F4},
                                 {0xA8A8A8, 0x000000},
                                 {0x2E3436, 0xFFFFFF},
                                 {0xF3F3F3, 0x2E3436}};
    for (const auto& pair : pairs) {
        const uint32_t weak = muted(pair[0], pair[1]);
        const uint32_t lit = mixed(pair[1], pair[0], 16); // under the pointer
        EXPECT_GE(contrast(weak, pair[1]), 4.5);
        EXPECT_GE(contrast(weak, lit), 4.5);
        EXPECT_LT(contrast(weak, pair[1]), contrast(pair[0], pair[1]));
    }
}

TEST(WrapText, breaks_at_the_spaces)
{
    EXPECT_EQ(wrap_text("one two  three", 56, chars),
              (std::vector<std::string>{"one two", "three"}));
    EXPECT_EQ(wrap_text("unbreakable a", 40, chars),
              (std::vector<std::string>{"unbreakable", "a"}));
    EXPECT_TRUE(wrap_text("", 40, chars).empty());
}

TEST(PopupLayout, the_header_has_room_for_the_values_that_will_come)
{
    PopupContent content;
    content.title = "A title that fills the window";
    content.value = "5%";
    const int narrow = layout_of(content).width;
    content.value_samples = {"1%", "100%"};
    const int roomy = layout_of(content).width;
    EXPECT_EQ(roomy - narrow, big_chars("100%") - big_chars("5%"));
    content.value = "100%";
    EXPECT_EQ(layout_of(content).width, roomy);
}

TEST(Dimmed, is_halfway_between_the_two_colors)
{
    EXPECT_EQ(dimmed(0xFFFFFF, 0x000000), 0x808080U);
    EXPECT_EQ(dimmed(0x102030, 0x102030), 0x102030U);
    EXPECT_EQ(dimmed(0xFF0000, 0x0000FF), 0x800080U);
}

TEST(ItemIcon, takes_no_room_unless_it_was_asked_for)
{
    ItemIcon icon;
    EXPECT_EQ(icon.width_for(30), 0);
    icon.room = true;
    EXPECT_EQ(ItemIcon::size_for(30), 18);
    EXPECT_GT(icon.width_for(30), ItemIcon::size_for(30));
}

TEST(PopupLayout, an_empty_window_has_only_its_margins)
{
    const PopupLayout layout = layout_of({});
    EXPECT_GT(layout.width, 0);
    EXPECT_GT(layout.height, 0);
    EXPECT_EQ(layout.header_height, 0);
    EXPECT_TRUE(layout.rows.empty());
}

TEST(PopupLayout, the_header_is_as_high_as_its_biggest_part)
{
    PopupContent content;
    content.icon = "weather-clear";
    content.title = "Prague";
    const PopupLayout with_icon = layout_of(content);
    EXPECT_EQ(with_icon.header_height, 36); // two icons
    content.icon.clear();
    content.value = "9";
    EXPECT_EQ(layout_of(content).header_height, 36); // the big value
    content.value.clear();
    EXPECT_EQ(layout_of(content).header_height, 34); // two lines
}

TEST(PopupLayout, a_badge_takes_room_before_the_value)
{
    PopupContent content;
    content.sections.push_back({"", {{"", std::string(40, 'a'), "WPA2"}}});
    const int plain = layout_of(content).width;
    content.sections[0].rows[0].badge = "system-lock-screen";
    EXPECT_EQ(layout_of(content).width, plain + 18 + 6); // the icon and a gap
}

TEST(PopupLayout, the_lines_follow_each_other_in_the_order_of_the_sections)
{
    PopupContent content;
    content.title = "T";
    content.sections.push_back(
            {"Today", {{"", "Wind", "5"}, {"", "Rain", "0"}}});
    content.sections.push_back({"", {{"", "Mon", "1"}}});
    const PopupLayout layout = layout_of(content);
    ASSERT_EQ(layout.rows.size(), 2U);
    ASSERT_EQ(layout.rows[0].size(), 2U);
    EXPECT_GT(layout.headings[0].height, 0);
    EXPECT_EQ(layout.headings[1].height, 0); // no heading, no room
    EXPECT_EQ(layout.rows[0][0].y,
              layout.headings[0].y + layout.headings[0].height);
    EXPECT_EQ(layout.rows[0][1].y,
              layout.rows[0][0].y + layout.rows[0][0].height);
    EXPECT_GT(layout.rows[1][0].y, layout.rows[0][1].y);
    EXPECT_GE(layout.height, layout.rows[1][0].y + layout.rows[1][0].height);
}

TEST(PopupLayout, is_as_wide_as_the_longest_line_but_not_wider_than_the_limit)
{
    PopupContent content;
    content.sections.push_back({"", {{"", std::string(60, 'a'), "1"}}});
    EXPECT_GT(layout_of(content).width, 60 * 8);
    EXPECT_EQ(layout_of(content, 300).width, 300);
    EXPECT_GE(layout_of({}).width, 240); // a short one has a minimum
}

TEST(PluginWidgets, a_label_with_an_icon_is_wider_than_one_without)
{
    const WidgetFont font;
    const ShellFonts shell_fonts;
    ItemIcon icon;
    icon.room = true;
    const PluginLabel plain("12", "12");
    const PluginLabel with("12", "12", icon);
    EXPECT_GT(with.get_width(), plain.get_width());
}

TEST(PluginWidgets, the_text_is_a_caption_of_the_font_of_the_style)
{
    const WidgetFont font;
    const ShellFonts shell_fonts;
    ::Display* display = tiny::get_display();
    const std::string text = "88:88";
    tiny::CaptionFont caption;
    const auto width_in = [&](const tiny::Widget& widget, bool small) {
        XftFont* full = widget.get_style().get_font();
        return panel_text_width(display, widget.get_padding(),
                                small ? caption.get(display, full) : full, text,
                                text);
    };

    const PluginLabel label(text, text);
    EXPECT_EQ(label.get_width(), width_in(label, true));
    EXPECT_LT(label.get_width(), width_in(label, false));
    const PluginButton button(text, text);
    EXPECT_EQ(button.get_width(), width_in(button, true));
}

TEST(Mixed, takes_a_part_of_the_second_color)
{
    EXPECT_EQ(mixed(0x000000, 0xFFFFFF, 0), 0x000000U);
    EXPECT_EQ(mixed(0x000000, 0xFFFFFF, 100), 0xFFFFFFU);
    EXPECT_EQ(mixed(0x000000, 0xFF8040, 50), 0x804020U);
}

namespace {

PopupRow action_row(const std::string& label, int action)
{
    PopupRow row;
    row.label = label;
    row.action = action;
    return row;
}

PopupContent two_sections()
{
    PopupContent content;
    PopupRow dim = action_row("dim", 5);
    dim.dim = true;
    PopupRow field;
    field.label = "Password";
    field.entry = true;
    field.action = 7;
    content.sections.push_back(
            {"First", {action_row("a", 0), {"", "plain", "x"}, dim}});
    content.sections.push_back({"Second", {action_row("b", 1), field}});
    return content;
}

} // namespace

TEST(PopupTargets, are_the_rows_with_an_action_or_a_field_that_are_not_dim)
{
    const std::vector<RowRef> targets = popup_targets(two_sections());
    ASSERT_EQ(targets.size(), 3U);
    EXPECT_EQ(targets[0], (RowRef{0, 0}));
    EXPECT_EQ(targets[1], (RowRef{1, 0}));
    EXPECT_EQ(targets[2], (RowRef{1, 1}));
    EXPECT_FALSE(RowRef{}.valid());
    EXPECT_TRUE(targets[0].valid());
    EXPECT_NE(targets[0], targets[1]);
}

TEST(PopupTargets, a_row_is_known_by_its_id_or_its_label)
{
    PopupRow row = action_row("Home", 1);
    EXPECT_EQ(row.key(), "Home");
    row.id = "ssid-1";
    EXPECT_EQ(row.key(), "ssid-1");
}

TEST(PopupRowAt, finds_only_the_rows_that_can_be_used)
{
    const PopupContent content = two_sections();
    const PopupLayout layout = layout_of(content);
    const auto middle = [&](size_t s, size_t r) {
        return layout.rows[s][r].y + layout.rows[s][r].height / 2;
    };
    EXPECT_EQ(popup_row_at(layout, content, middle(0, 0)), (RowRef{0, 0}));
    EXPECT_FALSE(popup_row_at(layout, content, middle(0, 1)).valid()); // plain
    EXPECT_FALSE(popup_row_at(layout, content, middle(0, 2)).valid()); // dim
    EXPECT_EQ(popup_row_at(layout, content, middle(1, 1)), (RowRef{1, 1}));
    EXPECT_FALSE(popup_row_at(layout, content, 0).valid());
    EXPECT_FALSE(popup_row_at(layout, content, 100000).valid());
    EXPECT_FALSE(popup_row_at(layout, content, -5).valid());
}

TEST(PopupScroll, stays_between_the_top_and_the_end_of_the_content)
{
    EXPECT_EQ(clamp_scroll(-10, 500, 200), 0);
    EXPECT_EQ(clamp_scroll(150, 500, 200), 150);
    EXPECT_EQ(clamp_scroll(900, 500, 200), 300);
    EXPECT_EQ(clamp_scroll(50, 100, 200), 0); // all of it is in the view
}

TEST(PopupScroll, moves_the_least_to_show_a_part)
{
    EXPECT_EQ(scroll_to_show(100, 120, 150, 200), 100); // already there
    EXPECT_EQ(scroll_to_show(100, 50, 80, 200), 50);    // above: its top
    EXPECT_EQ(scroll_to_show(100, 250, 320, 200), 120); // below: its bottom
    EXPECT_EQ(scroll_to_show(100, 0, 400, 200), 0);     // too big: its top
}

namespace {

//! A window of a plugin on the display, and what its rows did
class PopupTest : public ::testing::Test {
  protected:
    PopupTest(): anchor("x", "x")
    {
        anchor.realize(root_window(), 100, 10);
        anchor.map();
        popup.realize(root_window());
        popup.set_events();
        popup.set_action([this](int number, const std::string& text) {
            actions.emplace_back(number, text);
            if (on_action) {
                on_action();
            }
        });
    }

    void show(const PopupContent& content)
    {
        popup.open(content, anchor.get_window(), root_window());
    }

    void press(int y, unsigned button = Button1)
    {
        XEvent e = make_event(ButtonPress);
        e.xbutton.window = popup.get_window();
        e.xbutton.button = button;
        e.xbutton.y = y;
        send(popup.get_window(), e);
    }

    void move_to(int y)
    {
        XEvent e = make_event(MotionNotify);
        e.xmotion.window = popup.get_window();
        e.xmotion.y = y;
        send(popup.get_window(), e);
    }

    //! Inside of a row, as the pointer sees it
    int at(size_t section, size_t row) const
    {
        const PopupLayout::Line& line = popup.placed().rows[section][row];
        return line.y + line.height / 2 - popup.scrolled();
    }

    void key(KeySym sym) { type_key(popup.get_window(), sym); }

    WidgetFont font;
    ShellFonts shell_fonts;
    PluginLabel anchor;
    PluginPopup popup{nullptr};
    std::vector<std::pair<int, std::string>> actions;
    std::function<void()> on_action;
};

PopupContent many_rows(int count)
{
    PopupContent content;
    PopupSection section;
    for (int i = 0; i < count; ++i) {
        section.rows.push_back(action_row("row " + std::to_string(i), i));
    }
    content.sections.push_back(section);
    return content;
}

} // namespace

TEST_F(PopupTest, the_pointer_lights_a_row_that_can_be_used)
{
    PopupContent content = two_sections();
    content.sections[1].rows.pop_back(); // without the field
    show(content);
    EXPECT_FALSE(popup.selected_row().valid());
    move_to(at(0, 0));
    EXPECT_EQ(popup.selected_row(), (RowRef{0, 0}));
    move_to(at(0, 1)); // a row that only shows something
    EXPECT_EQ(popup.selected_row(), (RowRef{0, 0}));
    move_to(at(0, 2)); // a dim one
    EXPECT_EQ(popup.selected_row(), (RowRef{0, 0}));
    move_to(at(1, 0));
    EXPECT_EQ(popup.selected_row(), (RowRef{1, 0}));
    EXPECT_TRUE(actions.empty()); // moving does nothing
}

TEST_F(PopupTest, the_pointer_does_not_take_the_keys_from_a_field)
{
    show(two_sections());
    EXPECT_EQ(popup.selected_row(), (RowRef{1, 1})); // the field has the keys
    move_to(at(0, 0));
    EXPECT_EQ(popup.selected_row(), (RowRef{1, 1})); // and keeps them
    type_text(popup.get_window(), "ok");
    EXPECT_EQ(popup.typed(), "ok");
    press(at(0, 0)); // a click leaves it
    EXPECT_EQ(popup.selected_row(), (RowRef{0, 0}));
}

TEST_F(PopupTest, return_in_a_field_without_an_action_keeps_the_text)
{
    PopupContent content = two_sections();
    content.sections[1].rows[1].action = -1;
    show(content);
    type_text(popup.get_window(), "keep");
    key(XK_Return);
    EXPECT_EQ(popup.typed(), "keep");
    EXPECT_TRUE(actions.empty());
}

TEST_F(PopupTest, a_click_calls_the_action_of_the_row)
{
    show(two_sections());
    press(at(1, 0));
    ASSERT_EQ(actions.size(), 1U);
    EXPECT_EQ(actions[0], std::make_pair(1, std::string()));
    press(at(0, 1)); // nothing to do there
    press(at(0, 2));
    press(at(0, 0), Button3); // not the main button
    EXPECT_EQ(actions.size(), 1U);
}

TEST_F(PopupTest, the_arrows_and_return_work_without_a_pointer)
{
    show(many_rows(3));
    EXPECT_FALSE(popup.selected_row().valid());
    key(XK_Down);
    EXPECT_EQ(popup.selected_row(), (RowRef{0, 0}));
    key(XK_Tab);
    key(XK_Down);
    key(XK_Down); // the end: stays
    EXPECT_EQ(popup.selected_row(), (RowRef{0, 2}));
    key(XK_Up);
    EXPECT_EQ(popup.selected_row(), (RowRef{0, 1}));
    key(XK_Return);
    ASSERT_EQ(actions.size(), 1U);
    EXPECT_EQ(actions[0].first, 1);
    key(XK_Escape);
    EXPECT_FALSE(popup.get_maped());
}

TEST_F(PopupTest, up_from_nothing_goes_to_the_last_row)
{
    show(many_rows(3));
    key(XK_Up);
    EXPECT_EQ(popup.selected_row(), (RowRef{0, 2}));
}

TEST_F(PopupTest, keys_do_nothing_in_a_window_without_rows_to_use)
{
    show({});
    key(XK_Down);
    key(XK_Return);
    EXPECT_FALSE(popup.selected_row().valid());
    EXPECT_TRUE(actions.empty());
}

TEST_F(PopupTest, a_field_takes_the_typed_text_and_gives_it_with_return)
{
    show(two_sections());
    type_text(popup.get_window(), "abc");
    EXPECT_EQ(popup.typed(), "abc");
    key(XK_BackSpace);
    key(XK_Left);
    key(XK_Delete); // the "b" after the cursor
    type_text(popup.get_window(), "x");
    key(XK_Home);
    key(XK_End);
    key(XK_Right);
    EXPECT_EQ(popup.typed(), "ax");
    key(XK_Return);
    ASSERT_EQ(actions.size(), 1U);
    EXPECT_EQ(actions[0], std::make_pair(7, std::string("ax")));
    EXPECT_EQ(popup.typed(), ""); // given away, not kept
}

TEST_F(PopupTest, a_field_ignores_commands_and_keys_outside_of_it)
{
    show(two_sections());
    type_key(popup.get_window(), XK_a, ControlMask);
    EXPECT_EQ(popup.typed(), "");
    key(XK_Up); // away from the field
    type_text(popup.get_window(), "z");
    EXPECT_EQ(popup.typed(), "");
    key(XK_Left);
    key(XK_BackSpace);
    EXPECT_EQ(popup.typed(), "");
}

TEST_F(PopupTest, a_field_does_not_take_a_text_that_is_too_long)
{
    show(two_sections());
    type_text(popup.get_window(), std::string(300, 'a'));
    EXPECT_EQ(popup.typed().size(), 256U);
}

TEST_F(PopupTest,
       the_text_stays_when_the_window_is_shown_again_and_not_after_it_closes)
{
    show(two_sections());
    type_text(popup.get_window(), "keep");
    show(two_sections()); // a late answer
    EXPECT_EQ(popup.typed(), "keep");
    EXPECT_EQ(popup.selected_row(), (RowRef{1, 1}));

    PopupContent other = two_sections();
    other.sections[1].rows[1].label = "Another";
    show(other); // another field
    EXPECT_EQ(popup.typed(), "");

    type_text(popup.get_window(), "gone");
    popup.unmap();
    show(two_sections());
    EXPECT_EQ(popup.typed(), "");
}

TEST_F(PopupTest, a_late_answer_keeps_the_lit_row_by_its_id)
{
    PopupContent content = many_rows(3);
    content.sections[0].rows[1].id = "two";
    show(content);
    move_to(at(0, 1));
    ASSERT_EQ(popup.selected_row(), (RowRef{0, 1}));
    // the list changed: the same network is the first one now
    PopupContent shuffled = many_rows(3);
    std::swap(shuffled.sections[0].rows[0], shuffled.sections[0].rows[1]);
    shuffled.sections[0].rows[0].id = "two";
    show(shuffled);
    EXPECT_EQ(popup.selected_row(), (RowRef{0, 0}));
    show(many_rows(1)); // gone
    EXPECT_FALSE(popup.selected_row().valid());
}

TEST_F(PopupTest, a_field_that_appears_in_an_open_window_gets_the_keys)
{
    show(many_rows(3));
    move_to(at(0, 1));
    ASSERT_EQ(popup.selected_row(), (RowRef{0, 1}));
    show(two_sections()); // the user clicked a network that needs a password
    EXPECT_EQ(popup.selected_row(), (RowRef{1, 1}));
    type_text(popup.get_window(), "pw");
    EXPECT_EQ(popup.typed(), "pw");
}

TEST_F(PopupTest, an_action_may_show_the_window_again)
{
    show(many_rows(3));
    on_action = [this] { show(two_sections()); };
    press(at(0, 1));
    ASSERT_EQ(actions.size(), 1U);
    EXPECT_EQ(popup.placed().rows.size(), 2U);
}

TEST_F(PopupTest, a_high_window_is_scrolled_by_the_wheel_and_the_keys)
{
    show(many_rows(200));
    ASSERT_LT(popup.view(), popup.placed().height);
    EXPECT_EQ(popup.scrolled(), 0);
    press(10, Button4); // up at the top: stays
    EXPECT_EQ(popup.scrolled(), 0);
    press(10, Button5);
    const int one = popup.scrolled();
    EXPECT_GT(one, 0);
    press(10, Button5);
    EXPECT_GT(popup.scrolled(), one);
    press(10, Button4);
    EXPECT_EQ(popup.scrolled(), one);
    key(XK_Next);
    EXPECT_GT(popup.scrolled(), one);
    key(XK_Prior);
    EXPECT_EQ(popup.scrolled(), one);
    for (int i = 0; i < 100; ++i) {
        press(10, Button5);
    }
    EXPECT_EQ(popup.scrolled(), popup.placed().height - popup.view());
}

TEST_F(PopupTest, the_keys_scroll_to_the_row_that_is_lit_and_a_click_hits_it)
{
    show(many_rows(200));
    for (int i = 0; i < 120; ++i) {
        key(XK_Down);
    }
    EXPECT_EQ(popup.selected_row(), (RowRef{0, 119}));
    EXPECT_GT(popup.scrolled(), 0);
    const PopupLayout::Line& line = popup.placed().rows[0][119];
    EXPECT_GE(line.y - popup.scrolled(), 0);
    EXPECT_LE(line.y + line.height - popup.scrolled(), popup.view());
    press(at(0, 119)); // the pointer coordinates are of the window
    ASSERT_FALSE(actions.empty());
    EXPECT_EQ(actions.back().first, 119);
    for (int i = 0; i < 100; ++i) {
        key(XK_Down); // to the end: the whole end is shown
    }
    EXPECT_EQ(popup.scrolled(), popup.placed().height - popup.view());
    key(XK_Up);
    for (int i = 0; i < 300; ++i) {
        key(XK_Up);
    }
    EXPECT_EQ(popup.scrolled(), 0); // the first row shows what is above it
}

TEST_F(PopupTest, a_window_that_fits_is_not_scrolled)
{
    show(many_rows(2));
    EXPECT_EQ(popup.view(), popup.placed().height);
    press(10, Button5);
    EXPECT_EQ(popup.scrolled(), 0);
}

// ---- the faders of a mixer ----

namespace {

//! An output with a balance and two programs, then the devices
PopupContent mixer_content()
{
    PopupContent content;
    PopupSection mixer;
    mixer.heading = "Volume";
    PopupFader output;
    output.id = "out";
    output.label = "Output";
    output.level = 0.5;
    output.balance = 0.0;
    output.on_level = 0;
    output.on_balance = 1;
    output.on_mute = 2;
    PopupFader program;
    program.label = "Player";
    program.level = 0.25;
    program.on_level = 3;
    program.on_mute = 4;
    PopupFader fixed; // only shown
    fixed.label = "Fixed";
    fixed.level = 1;
    fixed.dim = true;
    fixed.on_level = 5;
    mixer.faders = {output, program, fixed};
    content.sections.push_back(mixer);
    PopupSection devices;
    devices.rows.push_back(action_row("Speakers", 6));
    content.sections.push_back(devices);
    return content;
}

RowRef fader_part(int fader, FaderPart part)
{
    return {0, fader, part};
}

class MixerTest : public PopupTest {
  protected:
    MixerTest()
    {
        popup.set_fader_action(
                [this](int number, FaderPart part, double value) {
                    changes.push_back({number, part, value});
                });
    }

    const FaderPlace& place(size_t fader) const
    {
        return popup.placed().faders.at(0).at(fader);
    }

    const PopupFader& fader(size_t index) const
    {
        return popup.content().sections.at(0).faders.at(index);
    }

    void pointer(int type, int x, int y, unsigned button = Button1)
    {
        XEvent e = make_event(type);
        if (type == MotionNotify) {
            e.xmotion.window = popup.get_window();
            e.xmotion.x = x;
            e.xmotion.y = y;
        } else {
            e.xbutton.window = popup.get_window();
            e.xbutton.button = button;
            e.xbutton.x = x;
            e.xbutton.y = y;
        }
        send(popup.get_window(), e);
    }

    //! Press or turn the wheel in the middle of a part
    void on(size_t index, FaderPart part, unsigned button = Button1)
    {
        const tiny::Rect& at = place(index).part(part);
        pointer(ButtonPress, at.x + at.width / 2, at.y + at.height / 2, button);
    }

    struct Change {
        int number;
        FaderPart part;
        double value;
    };
    std::vector<Change> changes;
};

} // namespace

TEST(Faders, stand_in_columns_with_the_balance_and_the_mute_below)
{
    const PopupContent content = mixer_content();
    const PopupLayout layout = layout_of(content);
    ASSERT_EQ(layout.faders.at(0).size(), 3U);
    const FaderPlace& first = layout.faders[0][0];
    const FaderPlace& second = layout.faders[0][1];
    EXPECT_EQ(first.column.y, second.column.y);
    EXPECT_GE(second.column.x, first.column.x + first.column.width);
    EXPECT_GE(first.balance.y, first.level.y + first.level.height);
    EXPECT_GE(first.mute.y, first.balance.y + first.balance.height);
    EXPECT_EQ(first.mute.y, second.mute.y); // the buttons are in one line
    EXPECT_EQ(second.balance.width, 0);     // it has none
    EXPECT_EQ(layout.faders[0][2].mute.width, 0);
    EXPECT_GE(layout.rows[1][0].y, first.column.y + first.column.height);
    EXPECT_GE(layout.width, 3 * first.column.width);
}

TEST(Faders, go_to_a_next_line_where_the_window_is_too_narrow)
{
    const PopupLayout layout = layout_of(mixer_content(), 180);
    const auto& faders = layout.faders.at(0);
    EXPECT_EQ(faders[0].column.x, faders[2].column.x);
    EXPECT_GT(faders[2].column.y, faders[0].column.y);
}

TEST(Faders, have_a_line_before_a_column_that_is_set_apart)
{
    PopupContent content = mixer_content();
    const PopupLayout plain = layout_of(content);
    content.sections.at(0).faders.at(2).divider = true;
    const PopupLayout layout = layout_of(content);
    const auto& faders = layout.faders.at(0);
    EXPECT_EQ(faders[2].column.y, faders[0].column.y); // still beside them
    EXPECT_EQ(faders[1].column.x, faders[0].column.x + faders[0].column.width);
    const int end = faders[1].column.x + faders[1].column.width;
    EXPECT_GT(faders[2].column.x, end);
    EXPECT_EQ(faders[2].divider.width, 1);
    EXPECT_GE(faders[2].divider.x, end);
    EXPECT_LT(faders[2].divider.x, faders[2].column.x);
    EXPECT_EQ(faders[2].divider.height, faders[2].column.height);
    EXPECT_EQ(faders[0].divider.width, 0);
    EXPECT_EQ(layout.height, plain.height);
    EXPECT_GE(layout.width, plain.width);
}

TEST(Faders, have_the_line_across_when_the_column_starts_a_new_line)
{
    PopupContent content = mixer_content();
    const PopupLayout plain = layout_of(content, 180);
    const int per_line =
            plain.faders.at(0)[1].column.y == plain.faders.at(0)[0].column.y
                    ? 2
                    : 1;
    ASSERT_GT(plain.faders.at(0)[2].column.y, plain.faders.at(0)[0].column.y);
    content.sections.at(0).faders.at(static_cast<size_t>(per_line)).divider =
            true;
    const PopupLayout layout = layout_of(content, 180);
    const auto& faders = layout.faders.at(0);
    const FaderPlace& apart = faders[static_cast<size_t>(per_line)];
    const FaderPlace& above = faders[static_cast<size_t>(per_line - 1)];
    EXPECT_EQ(apart.divider.height, 1);
    EXPECT_GE(apart.divider.width, apart.column.width);
    EXPECT_GE(apart.divider.y, above.column.y + above.column.height);
    EXPECT_LT(apart.divider.y, apart.column.y);
    EXPECT_GT(layout.height, plain.height); // room for the line
}

TEST(Faders, have_no_line_before_the_first_column)
{
    PopupContent content = mixer_content();
    content.sections.at(0).faders.at(0).divider = true;
    const PopupLayout layout = layout_of(content);
    EXPECT_EQ(layout.faders.at(0)[0].divider.width, 0);
    EXPECT_EQ(layout.faders.at(0)[0].column.x,
              layout_of(mixer_content()).faders.at(0)[0].column.x);
}

TEST(Faders, tell_the_level_and_the_balance_at_a_place)
{
    const tiny::Rect slider{10, 100, 60, 110};
    EXPECT_DOUBLE_EQ(level_at(slider, 5, 105), 1);
    EXPECT_DOUBLE_EQ(level_at(slider, 5, 205), 0);
    EXPECT_DOUBLE_EQ(level_at(slider, 5, 155), 0.5);
    EXPECT_DOUBLE_EQ(level_at(slider, 5, -100), 1);
    EXPECT_DOUBLE_EQ(level_at(slider, 5, 900), 0);
    EXPECT_EQ(knob_y(slider, 5, 0.5), 155);
    EXPECT_EQ(knob_y(slider, 5, 7), 105);

    const tiny::Rect across{0, 0, 120, 16};
    const int middle = balance_x(across, 16, 0);
    EXPECT_EQ(balance_at(across, 16, middle), 0);
    EXPECT_EQ(balance_at(across, 16, middle + 1), 0); // near it is it
    EXPECT_EQ(balance_at(across, 16, 0), -1);
    EXPECT_EQ(balance_at(across, 16, 500), 1);
    EXPECT_GT(balance_at(across, 16, middle + 20), 0.3);
    EXPECT_EQ(percent_text(0.456), "46%");
    EXPECT_EQ(percent_text(-1), "0%");
}

TEST(Faders, are_targets_with_a_part_each_before_the_rows)
{
    const std::vector<RowRef> targets = popup_targets(mixer_content());
    const std::vector<RowRef> wanted = {
            fader_part(0, FaderPart::Level), fader_part(0, FaderPart::Balance),
            fader_part(0, FaderPart::Mute),  fader_part(1, FaderPart::Level),
            fader_part(1, FaderPart::Mute),  {1, 0}};
    EXPECT_EQ(targets, wanted);
}

TEST_F(MixerTest, a_slider_is_set_where_it_is_pressed_and_follows_a_drag)
{
    show(mixer_content());
    const tiny::Rect at = place(0).level;
    pointer(ButtonPress, at.x + 3, at.y);
    ASSERT_EQ(changes.size(), 1U);
    EXPECT_EQ(changes[0].number, 0);
    EXPECT_EQ(changes[0].value, 1);
    pointer(MotionNotify, at.x + 300, at.y + at.height + 50); // anywhere
    ASSERT_EQ(changes.size(), 2U);
    EXPECT_EQ(changes[1].value, 0);
    EXPECT_EQ(fader(0).level, 0);
    pointer(ButtonRelease, at.x, at.y);
    pointer(MotionNotify, at.x, at.y);
    EXPECT_EQ(changes.size(), 2U);
}

TEST_F(MixerTest, a_late_answer_does_not_move_the_slider_that_is_held)
{
    show(mixer_content());
    const tiny::Rect at = place(1).level;
    pointer(ButtonPress, at.x + 3, at.y);
    show(mixer_content()); // what the system said a moment ago
    EXPECT_EQ(fader(1).level, 1);
    pointer(MotionNotify, at.x + 3, at.y + at.height);
    EXPECT_EQ(fader(1).level, 0);
    pointer(ButtonRelease, at.x, at.y);
    show(mixer_content());
    EXPECT_EQ(fader(1).level, 0.25);
}

TEST_F(MixerTest, the_balance_is_dragged_and_the_button_mutes)
{
    show(mixer_content());
    const tiny::Rect at = place(0).balance;
    pointer(ButtonPress, at.x + at.width - 1, at.y + 2);
    pointer(ButtonRelease, at.x, at.y);
    ASSERT_EQ(changes.size(), 1U);
    EXPECT_EQ(changes[0].part, FaderPart::Balance);
    EXPECT_EQ(changes[0].number, 1);
    EXPECT_EQ(changes[0].value, 1);
    on(1, FaderPart::Mute);
    ASSERT_EQ(changes.size(), 2U);
    EXPECT_EQ(changes[1].number, 4);
    EXPECT_EQ(changes[1].value, 1);
    EXPECT_TRUE(fader(1).muted);
    on(1, FaderPart::Mute);
    EXPECT_EQ(changes.back().value, 0);
    on(2, FaderPart::Level); // a dim one
    EXPECT_EQ(changes.size(), 3U);
}

TEST_F(MixerTest, the_wheel_moves_the_slider_under_the_pointer)
{
    show(mixer_content());
    on(0, FaderPart::Level, Button4);
    EXPECT_NEAR(fader(0).level, 0.55, 0.001);
    on(0, FaderPart::Mute, Button5); // over the button: the level
    EXPECT_NEAR(fader(0).level, 0.5, 0.001);
    on(0, FaderPart::Balance, Button5);
    EXPECT_NEAR(fader(0).balance.value_or(-9), -0.1, 0.001);
    const size_t before = changes.size();
    pointer(ButtonPress, 1, 1, Button4); // elsewhere: it only scrolls
    on(0, FaderPart::Level, Button3);
    EXPECT_EQ(changes.size(), before);
}

TEST_F(MixerTest, a_level_over_the_full_one_is_not_cut_by_a_step_up)
{
    PopupContent content = mixer_content();
    content.sections[0].faders[0].level = 1.2;
    show(content);
    on(0, FaderPart::Level, Button4);
    EXPECT_TRUE(changes.empty());
    on(0, FaderPart::Level, Button5); // the function is never told more than 1
    ASSERT_EQ(changes.size(), 1U);
    EXPECT_EQ(changes[0].value, 1);
}

TEST_F(MixerTest, a_slider_that_moves_while_it_is_held_keeps_its_value)
{
    PopupContent told = mixer_content();
    told.sections.insert(told.sections.begin(),
                         PopupSection("", {{"", "It failed", ""}}));
    show(told);
    const tiny::Rect at = popup.placed().faders.at(1).at(0).level;
    const int x = at.x + at.width / 2;
    const int y = at.y + at.height / 3;
    pointer(ButtonPress, x, y);
    ASSERT_EQ(changes.size(), 1U);
    show(mixer_content()); // the line over the faders went away
    ASSERT_LT(place(0).level.y, at.y);
    pointer(MotionNotify, x, y); // the pointer did not move
    EXPECT_EQ(fader(0).level, changes[0].value);
    pointer(MotionNotify, x, y + at.height);
    EXPECT_EQ(fader(0).level, 0);
    pointer(ButtonRelease, x, y);
    on(0, FaderPart::Level); // a new press is read where it is
    EXPECT_NEAR(fader(0).level, 0.5, 0.02);
}

TEST_F(MixerTest, a_motion_after_the_release_is_not_a_part_of_the_drag)
{
    show(mixer_content());
    const tiny::Rect at = place(1).level;
    pointer(ButtonPress, at.x + 3, at.y);
    // all of them wait in the queue when the first one is handled
    Display* const display = tiny::get_display();
    const auto queue = [&](int type, int y) {
        XEvent e = make_event(type);
        if (type == MotionNotify) {
            e.xmotion.window = popup.get_window();
            e.xmotion.x = at.x + 3;
            e.xmotion.y = y;
        } else {
            e.xbutton.window = popup.get_window();
            e.xbutton.button = Button1;
        }
        XPutBackEvent(display, &e);
    };
    XSync(display, False);
    queue(MotionNotify, at.y); // the last of the queue
    queue(ButtonRelease, 0);
    queue(MotionNotify, at.y + at.height); // the drag goes to the bottom
    pointer(MotionNotify, at.x + 3, at.y + at.height / 2);
    EXPECT_EQ(fader(1).level, 0);
    XEvent e;
    while (XCheckWindowEvent(display, popup.get_window(),
                             ButtonReleaseMask | PointerMotionMask,
                             &e) != False) {}
}

TEST_F(MixerTest, two_faders_of_the_same_name_are_not_mistaken)
{
    PopupContent content = mixer_content();
    content.sections[0].faders[0].id.clear();
    content.sections[0].faders[0].label = "Player";
    PopupSection again = content.sections[0];
    again.heading = "More";
    content.sections.push_back(again);
    show(content);
    const tiny::Rect at = place(1).level; // the second "Player"
    pointer(ButtonPress, at.x + 3, at.y);
    show(content);
    EXPECT_EQ(popup.selected_row(), fader_part(1, FaderPart::Level));
    EXPECT_EQ(fader(0).level, 0.5);
    EXPECT_EQ(fader(1).level, 1);
    pointer(ButtonRelease, at.x, at.y);
    const tiny::Rect other = popup.placed().faders.at(2).at(1).level;
    pointer(ButtonPress, other.x + 3, other.y - popup.scrolled());
    show(content);
    EXPECT_EQ(popup.selected_row(), (RowRef{2, 1, FaderPart::Level}));
}

TEST_F(MixerTest, the_keys_show_the_whole_fader_of_a_scrolled_window)
{
    PopupContent content = mixer_content();
    content.sections.push_back(many_rows(200).sections[0]);
    show(content);
    key(XK_Tab);
    for (int i = 0; i < 20; ++i) {
        key(XK_Next); // Page Down
    }
    ASSERT_GT(popup.scrolled(), place(0).column.y);
    key(XK_Right);
    EXPECT_EQ(popup.selected_row(), fader_part(1, FaderPart::Level));
    EXPECT_LE(popup.scrolled(), popup.placed().headings.at(0).y);
}

TEST_F(MixerTest, the_keys_move_the_sliders_and_go_between_them)
{
    show(mixer_content());
    key(XK_Tab);
    EXPECT_EQ(popup.selected_row(), fader_part(0, FaderPart::Level));
    key(XK_Up);
    EXPECT_NEAR(fader(0).level, 0.55, 0.001);
    key(XK_End);
    EXPECT_EQ(fader(0).level, 0);
    key(XK_Home);
    EXPECT_EQ(fader(0).level, 1);
    key(XK_Right);
    EXPECT_EQ(popup.selected_row(), fader_part(1, FaderPart::Level));
    key(XK_Right); // the dim one is not a place
    EXPECT_EQ(popup.selected_row(), fader_part(1, FaderPart::Level));
    key(XK_m);
    EXPECT_TRUE(fader(1).muted);
    key(XK_Left);
    key(XK_Tab);
    EXPECT_EQ(popup.selected_row(), fader_part(0, FaderPart::Balance));
    key(XK_Left);
    EXPECT_NEAR(fader(0).balance.value_or(-9), -0.1, 0.001);
    key(XK_Home);
    EXPECT_EQ(fader(0).balance.value_or(-9), 0);
    key(XK_Down);
    EXPECT_EQ(popup.selected_row(), fader_part(0, FaderPart::Mute));
    key(XK_space);
    EXPECT_TRUE(fader(0).muted);
    key(XK_Right);
    EXPECT_EQ(popup.selected_row(), fader_part(1, FaderPart::Mute));
    key(XK_Return);
    EXPECT_FALSE(fader(1).muted);
    key(XK_Up);
    EXPECT_EQ(popup.selected_row(), fader_part(1, FaderPart::Level));
    key(XK_Tab);
    key(XK_Down); // from the button to the rows
    EXPECT_EQ(popup.selected_row(), (RowRef{1, 0}));
    key(XK_Return);
    ASSERT_EQ(actions.size(), 1U);
    EXPECT_EQ(actions[0].first, 6);
    key(XK_Up);
    EXPECT_EQ(popup.selected_row(), fader_part(1, FaderPart::Mute));
    key(XK_Up);
    key(XK_Left);
    key(XK_Tab);
    key(XK_Up);
    EXPECT_EQ(popup.selected_row(), fader_part(0, FaderPart::Level));
    show(mixer_content()); // what is lit stays
    EXPECT_EQ(popup.selected_row(), fader_part(0, FaderPart::Level));
    key(XK_Escape);
    EXPECT_FALSE(popup.get_maped());
}

//! The mixer with a device behind the name of the output
PopupContent named_content()
{
    PopupContent content = mixer_content();
    PopupFader& output = content.sections[0].faders[0];
    output.tooltip = "A speaker with a very long name that does not fit on "
                     "one line of the window of the mixer at all";
    output.on_label = 7;
    content.sections[0].faders[1].tooltip = "The player";
    PopupRow used("", "Speakers", "");
    used.marked = true;
    content.sections[1].rows.push_back(used);
    return content;
}

TEST_F(MixerTest, the_name_under_the_pointer_has_its_tooltip)
{
    show(named_content());
    const tiny::Rect name = place(0).label;
    const int x = name.x + name.width / 2;
    const int y = name.y + name.height / 2;
    pointer(MotionNotify, x, y);
    EXPECT_EQ(popup.hinted(), "out");
    send(popup.get_window(), make_event(Expose));
    const tiny::Rect other = place(1).label; // one that can't be clicked
    pointer(MotionNotify, other.x + 1, other.y + 1);
    EXPECT_EQ(popup.hinted(), "Player");
    pointer(MotionNotify, 1, popup.placed().height - 1);
    EXPECT_EQ(popup.hinted(), "");
    pointer(MotionNotify, x, y);
    send(popup.get_window(), make_event(LeaveNotify));
    EXPECT_EQ(popup.hinted(), "");
    pointer(MotionNotify, x, y);
    popup.unmap();
    EXPECT_EQ(popup.hinted(), "");
}

TEST_F(MixerTest, a_click_on_a_name_tells_the_plugin)
{
    show(named_content());
    pointer(MotionNotify, place(0).label.x + place(0).label.width / 2,
            place(0).label.y + 1);
    on(0, FaderPart::Label);
    ASSERT_EQ(changes.size(), 1U);
    EXPECT_EQ(changes[0].number, 7);
    EXPECT_EQ(changes[0].part, FaderPart::Label);
    EXPECT_EQ(popup.hinted(), ""); // it does not cover what opens
    on(1, FaderPart::Label);       // a name without a function
    EXPECT_EQ(changes.size(), 1U);
    on(0, FaderPart::Label, Button5); // the wheel over it: the level
    ASSERT_EQ(changes.size(), 2U);
    EXPECT_EQ(changes[1].part, FaderPart::Level);
}

TEST_F(MixerTest, the_keys_come_to_a_name_and_open_it)
{
    show(named_content());
    key(XK_Tab);
    EXPECT_EQ(popup.selected_row(), fader_part(0, FaderPart::Label));
    EXPECT_EQ(popup.hinted(), "out");
    key(XK_Return);
    key(XK_space);
    ASSERT_EQ(changes.size(), 2U);
    EXPECT_EQ(changes[1].part, FaderPart::Label);
    key(XK_Right); // no other name to go to
    EXPECT_EQ(popup.selected_row(), fader_part(0, FaderPart::Label));
    key(XK_Down);
    EXPECT_EQ(popup.selected_row(), fader_part(0, FaderPart::Level));
    EXPECT_EQ(popup.hinted(), "");
    key(XK_Escape);
    show(named_content());
    key(XK_Tab);
    key(XK_Up); // nothing is over it
    EXPECT_EQ(popup.selected_row(), fader_part(0, FaderPart::Label));
    key(XK_Escape);
    EXPECT_EQ(popup.hinted(), "");
}

TEST_F(MixerTest, a_window_that_is_shown_again_stays_where_it_is)
{
    PopupContent content = named_content();
    content.title = "A title that is long enough to give the window its width";
    content.value = "5%";
    content.value_samples = {"100%", "Muted"};
    show(content);
    const XWindowAttributes before = attributes_of(popup.get_window());
    content.value = "100%";
    show(content);
    const XWindowAttributes after = attributes_of(popup.get_window());
    EXPECT_EQ(after.width, before.width);
    EXPECT_EQ(after.x, before.x);
    content.sections[1].rows.push_back(action_row("more", 9)); // higher
    show(content);
    EXPECT_GT(attributes_of(popup.get_window()).height, before.height);
    // the server keeps what is shown while the size changes
    EXPECT_EQ(attributes_of(popup.get_window()).bit_gravity, NorthWestGravity);
    EXPECT_TRUE(popup.get_maped());
}

TEST_F(PopupTest, an_icon_of_a_button_that_does_not_change_is_not_drawn_again)
{
    PluginButton button("50%", "100%");
    button.realize(root_window(), 0, 0);
    button.map();
    button.set_icon("a", "b");
    const ::Window window = button.get_window();
    GC gc = XCreateGC(tiny::get_display(), window, 0, nullptr);
    XSetForeground(tiny::get_display(), gc, 0xFF00FF);
    XFillRectangle(tiny::get_display(), window, gc, 0, 0, 2, 2);
    button.set_icon("a", "b");
    const XWindowAttributes at = attributes_of(window);
    EXPECT_EQ(Image(window, at.width, at.height).at(0, 0), 0xFF00FFU);
    button.set_icon("c", "b");
    EXPECT_NE(Image(window, at.width, at.height).at(0, 0), 0xFF00FFU);
    XFreeGC(tiny::get_display(), gc);
}

TEST_F(MixerTest, the_tooltip_goes_with_its_fader)
{
    PopupContent content = named_content();
    PopupFader twin = content.sections[0].faders[1]; // of the same name
    twin.tooltip = "The other player";
    content.sections[0].faders[2] = twin;
    show(content);
    pointer(MotionNotify, place(2).label.x + 1, place(2).label.y + 1);
    EXPECT_EQ(popup.hinted(), "Player");
    PopupSection message; // everything moves down by a section
    message.rows.push_back(action_row("Switching", -1));
    content.sections.insert(content.sections.begin(), message);
    show(content);
    EXPECT_EQ(popup.hinted(), "Player");
    content.sections.erase(content.sections.begin() + 1); // it is gone
    show(content);
    EXPECT_EQ(popup.hinted(), "");
}

TEST_F(MixerTest, the_name_is_lit_again_when_its_list_is_closed)
{
    const PopupContent open_list = named_content();
    PopupContent closed = open_list;
    closed.sections.pop_back();
    show(closed);
    key(XK_Tab);
    key(XK_Return); // the plugin shows the list
    show(open_list);
    for (int i = 0; i < 20; ++i) {
        key(XK_Tab); // to its end
    }
    EXPECT_EQ(popup.selected_row(), (RowRef{1, 0}));
    show(closed);
    EXPECT_EQ(popup.selected_row(), fader_part(0, FaderPart::Label));
}

TEST_F(MixerTest, draws_the_line_between_two_groups_of_faders)
{
    PopupContent content = mixer_content();
    content.sections.at(0).faders.at(2).divider = true;
    show(content);
    pump_events();
    const tiny::Rect at = place(2).divider;
    ASSERT_GT(at.height, 0);
    const XWindowAttributes window = attributes_of(popup.get_window());
    const Image image(popup.get_window(), window.width, window.height);
    const auto ground = image.at(at.x - 1, at.y + at.height / 2);
    EXPECT_NE(image.at(at.x, at.y + at.height / 2), ground);
    EXPECT_EQ(image.at(at.x + 1, at.y + at.height / 2), ground);
}

TEST_F(MixerTest, draws_the_sliders_also_muted_ones_and_with_icons)
{
    tiny::wm::SymbolicIcons icons(tiny::get_display(), root_window(), {"data"});
    PluginPopup drawn(&icons);
    drawn.realize(root_window());
    drawn.set_events();
    PopupContent content = mixer_content();
    content.sections[0].faders[0].muted = true;
    content.sections[0].faders[1].muted = true;
    content.sections[0].faders[1].icon = "audio-input-microphone";
    drawn.open(content, anchor.get_window(), root_window());
    send(drawn.get_window(), make_event(Expose));
    const XWindowAttributes at = attributes_of(drawn.get_window());
    const Image image(drawn.get_window(), at.width, at.height);
    // the track of the first slider has the color of a part that is muted
    const FaderPlace& first = drawn.placed().faders[0][0];
    const auto bg = tiny::wm::shell_theme.panel_widgets.normal_bg;
    EXPECT_NE(image.at(first.level.x + first.level.width / 2,
                       first.level.y + first.level.height - 12),
              bg);
    EXPECT_NE(image.at(first.mute.x + 1, first.mute.y + 1), bg); // pressed
}
