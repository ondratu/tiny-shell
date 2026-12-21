#include <gtest/gtest.h>

#include <X11/keysym.h>

#include <set>

#include <string>
#include <vector>

#include "app/settings_form.h"

using tiny::Rect;
using tiny::app::SettingsForm;
using Field = SettingsForm::Field;
using Key = SettingsForm::Key;
using Result = SettingsForm::Result;
using View = SettingsForm::View;
using Pane = SettingsForm::Pane;
using Strings = std::vector<std::string>;

namespace {

const Strings families = {"Alpha",   "Beta Mono", "Gamma", "Delta Mono",
                          "Epsilon", "Zeta",      "Eta",   "Theta",
                          "Iota",    "Kappa"};

SettingsForm::Values V(const char* font, const char* terminal,
                       const char* scale)
{
    return {font, terminal, scale, "12", "", "", "", ""};
}

//! A form that shows the Fonts: most of the tests are about the text fields
//! there (the program itself starts in the first section, Appearance)
SettingsForm make(const SettingsForm::Values& values = V("Gamma", "xterm -e",
                                                         "1"),
                  const Strings& list = families)
{
    SettingsForm form(values, list, SettingsForm::Metrics());
    form.resize(500, 600);
    form.set_section(SettingsForm::Section::Fonts);
    return form;
}

int center_x(const Rect& r)
{
    return r.x + r.width / 2;
}

int center_y(const Rect& r)
{
    return r.y + r.height / 2;
}

//! The form with the focus on a field: its section shows, then Tab
void focus_on(SettingsForm& form, Field field)
{
    form.set_section(SettingsForm::section_of(field));
    while (form.focus() != field) {
        form.key(Key::Tab);
    }
}

//! A click in the middle of a rectangle
bool click(SettingsForm& form, const Rect& r)
{
    form.press(center_x(r), center_y(r));
    return form.release(center_x(r), center_y(r));
}

} // namespace

TEST(SettingsFormTest, starts_with_the_values_and_the_font_field_focused)
{
    const SettingsForm form = make();

    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.result(), Result::Editing);
    EXPECT_EQ(form.focus(), Field::Font);
    EXPECT_EQ(form.text(Field::Font), "Gamma");
    EXPECT_EQ(form.text(Field::Terminal), "xterm -e");
    EXPECT_EQ(form.text(Field::Scale), "1");
    EXPECT_EQ(form.values().font, "Gamma");
    EXPECT_TRUE(form.problem().empty());
}

TEST(SettingsFormTest, metrics_follow_the_scale)
{
    const auto one = SettingsForm::Metrics::scaled(1);
    const auto two = SettingsForm::Metrics::scaled(2);

    EXPECT_EQ(two.margin, 2 * one.margin);
    EXPECT_EQ(two.row_height, 2 * one.row_height);
    EXPECT_EQ(two.text_size, 2 * one.text_size);
    EXPECT_EQ(two.choose_width, 2 * one.choose_width);
    EXPECT_EQ(two.label_width, 2 * one.label_width);
    EXPECT_EQ(two.button_width, 2 * one.button_width);
    EXPECT_EQ(two.row_gap, 2 * one.row_gap);
}

TEST(SettingsFormTest, the_form_has_the_fields_one_under_another)
{
    const SettingsForm form = make();

    const Rect font = form.field_rect(Field::Font);
    const Rect size = form.field_rect(Field::Size);
    const Rect rgba = form.field_rect(Field::Rgba);
    EXPECT_LT(font.y + font.height, size.y);
    EXPECT_LT(size.y + size.height, rgba.y);
    EXPECT_EQ(form.label_rect(Field::Size).y, size.y);
    // the font field leaves room for the button that opens the list
    EXPECT_LT(font.x + font.width, form.choose_rect().x);
    EXPECT_EQ(size.x + size.width,
              form.choose_rect().x + form.choose_rect().width);
    // the buttons are at the bottom, Cancel left of Save
    EXPECT_LT(form.cancel_rect().x, form.save_rect().x);
    EXPECT_GT(form.save_rect().y, rgba.y);
    EXPECT_LE(form.save_rect().y + form.save_rect().height, 600);
    EXPECT_GT(form.message_rect().y, rgba.y);
    EXPECT_LT(form.message_rect().y + form.message_rect().height,
              form.save_rect().y + form.save_rect().height);
}

TEST(SettingsFormTest, the_fields_are_right_of_the_panel_with_the_sections)
{
    const SettingsForm form = make();

    const int panel = form.sidebar_rect().width;
    EXPECT_GT(panel, 0);
    EXPECT_EQ(form.sidebar_rect().height, 600);
    for (const Field f : {Field::Font, Field::Scale, Field::Terminal}) {
        EXPECT_GE(form.label_rect(f).x, panel);
        EXPECT_GE(form.field_rect(f).x, form.label_rect(f).x);
    }
    EXPECT_GT(form.message_rect().x, panel);
}

TEST(SettingsFormTest, the_form_height_shows_everything)
{
    SettingsForm form = make();
    form.resize(500, form.form_height());

    EXPECT_GE(form.save_rect().y,
              form.message_rect().y + form.message_rect().height);
}

TEST(SettingsFormTest, a_tiny_window_does_not_make_negative_sizes)
{
    SettingsForm form = make();
    form.resize(0, 0);

    EXPECT_GE(form.field_rect(Field::Font).width, 1);
    EXPECT_GE(form.field_rect(Field::Terminal).width, 1);
    EXPECT_GE(form.message_rect().width, 1);
    EXPECT_GE(form.section_rect(SettingsForm::Section::Fonts).height, 1);
    EXPECT_GE(form.search_rect().width, 1);
    EXPECT_GE(form.visible_rows(), 1u);
}

TEST(SettingsFormTest, typing_goes_to_the_focused_field)
{
    SettingsForm form = make();

    EXPECT_TRUE(form.type("X"));
    EXPECT_EQ(form.text(Field::Font), "GammaX");
    focus_on(form, Field::Terminal);
    EXPECT_TRUE(form.type(" -x"));
    EXPECT_EQ(form.text(Field::Terminal), "xterm -e -x");
    focus_on(form, Field::Size);
    EXPECT_TRUE(form.type("5"));
    EXPECT_EQ(form.text(Field::Size), "125");
}

TEST(SettingsFormTest, control_characters_are_not_typed)
{
    SettingsForm form = make();

    EXPECT_FALSE(form.type(""));
    EXPECT_FALSE(form.type("\r"));
    EXPECT_FALSE(form.type("\t\x1b"));
    EXPECT_FALSE(form.type("\x7f"));
    EXPECT_TRUE(form.type("a\nb"));
    EXPECT_EQ(form.text(Field::Font), "Gammaab");
}

TEST(SettingsFormTest, backspace_deletes_a_whole_utf8_character)
{
    SettingsForm form = make(V("", "", ""));

    EXPECT_FALSE(form.key(Key::Back)); // nothing to delete
    form.type("a\xC5\x99");            // a, r with a caron
    EXPECT_TRUE(form.key(Key::Back));
    EXPECT_EQ(form.text(Field::Font), "a");
    EXPECT_TRUE(form.key(Key::Back));
    EXPECT_TRUE(form.text(Field::Font).empty());
}

TEST(SettingsFormTest, tab_goes_round_the_fields_of_the_section_and_back)
{
    SettingsForm form = make();

    for (const Field next : {Field::Size, Field::Style, Field::Antialias,
                             Field::Hinting, Field::Rgba}) {
        form.key(Key::Tab);
        EXPECT_EQ(form.focus(), next);
    }
    // the way round goes by the panel with the sections
    form.key(Key::Tab);
    EXPECT_TRUE(form.sidebar_focused());
    form.key(Key::Tab);
    EXPECT_FALSE(form.sidebar_focused());
    EXPECT_EQ(form.focus(), Field::Font);
    form.key(Key::BackTab);
    EXPECT_TRUE(form.sidebar_focused());
    form.key(Key::BackTab);
    EXPECT_EQ(form.focus(), Field::Rgba);
    form.key(Key::BackTab);
    EXPECT_EQ(form.focus(), Field::Hinting);
    form.key(Key::Tab);
    EXPECT_EQ(form.focus(), Field::Rgba);
    form.key(Key::BackTab);
    EXPECT_EQ(form.focus(), Field::Hinting);
}

TEST(SettingsFormTest, a_section_with_one_field_keeps_the_focus_on_it)
{
    SettingsForm form = make();
    form.set_section(SettingsForm::Section::Plugins);

    form.key(Key::Tab);
    EXPECT_EQ(form.focus(), Field::Plugins);
    form.key(Key::BackTab);
    EXPECT_EQ(form.focus(), Field::Plugins);
}

TEST(SettingsFormTest, the_arrows_move_between_the_fields)
{
    SettingsForm form = make();

    form.key(Key::Up); // from the first field to the panel with the sections
    EXPECT_TRUE(form.sidebar_focused());
    form.key(Key::Tab); // and to the first field again
    EXPECT_EQ(form.focus(), Field::Font);
    EXPECT_EQ(form.view(), View::Form);
    form.key(Key::Tab);
    form.key(Key::Down);
    EXPECT_EQ(form.focus(), Field::Style);
    form.key(Key::Up);
    EXPECT_EQ(form.focus(), Field::Size);
}

TEST(SettingsFormTest, the_page_keys_do_nothing_in_the_form)
{
    SettingsForm form = make();

    for (const Key key : {Key::PageUp, Key::PageDown}) {
        EXPECT_FALSE(form.key(key));
    }
}

TEST(SettingsFormTest, a_click_into_a_field_focuses_it)
{
    SettingsForm form = make();

    EXPECT_TRUE(click(form, form.field_rect(Field::Style)));
    EXPECT_EQ(form.focus(), Field::Style);
    EXPECT_TRUE(click(form, form.field_rect(Field::Size)));
    EXPECT_EQ(form.focus(), Field::Size);
    EXPECT_TRUE(click(form, form.field_rect(Field::Font)));
    EXPECT_EQ(form.focus(), Field::Font);
}

TEST(SettingsFormTest, a_press_that_moves_away_before_the_release_does_nothing)
{
    SettingsForm form = make();

    const Rect scale = form.field_rect(Field::Size);
    form.press(center_x(scale), center_y(scale));
    const Rect terminal = form.field_rect(Field::Style);
    EXPECT_FALSE(form.release(center_x(terminal), center_y(terminal)));
    EXPECT_EQ(form.focus(), Field::Font);
    // a release without a press
    EXPECT_FALSE(form.release(center_x(scale), center_y(scale)));
    // a click into nothing
    form.press(0, 0);
    EXPECT_FALSE(form.release(0, 0));
}

TEST(SettingsFormTest, the_problems_of_the_fields_are_told)
{
    SettingsForm form = make(V("", "", "big"));

    EXPECT_FALSE(form.problem(Field::Font).empty());
    EXPECT_FALSE(form.problem(Field::Terminal).empty());
    EXPECT_FALSE(form.problem(Field::Scale).empty());
    EXPECT_EQ(form.problem(), form.problem(Field::Font));

    form.type("Gamma");
    EXPECT_EQ(form.problem(), form.problem(Field::Terminal));
    focus_on(form, Field::Terminal);
    form.type("xterm -e");
    EXPECT_TRUE(form.problem(Field::Terminal).empty());
    EXPECT_EQ(form.problem(), form.problem(Field::Scale));
}

TEST(SettingsFormTest, a_blank_terminal_is_a_problem)
{
    const SettingsForm form = make(V("Gamma", "   ", "1"));

    EXPECT_FALSE(form.problem(Field::Terminal).empty());
}

TEST(SettingsFormTest, the_values_to_write_have_no_blanks_at_the_ends)
{
    const SettingsForm form = make(V(" Gamma ", " foot -e", "2 "));

    const auto values = form.clean_values();
    EXPECT_EQ(values.font, "Gamma");
    EXPECT_EQ(values.terminal, "foot -e");
    EXPECT_EQ(values.scale, "2");
}

TEST(SettingsFormTest, save_asks_to_write_when_all_is_right)
{
    SettingsForm form = make();

    EXPECT_TRUE(click(form, form.save_rect()));
    EXPECT_EQ(form.result(), Result::Saved);
}

TEST(SettingsFormTest, return_saves_from_any_field)
{
    SettingsForm form = make();
    form.key(Key::Tab);

    EXPECT_TRUE(form.key(Key::Return));
    EXPECT_EQ(form.result(), Result::Saved);
}

TEST(SettingsFormTest, nothing_is_saved_while_something_is_wrong)
{
    SettingsForm form = make(V("Gamma", "xterm -e", "0"));

    click(form, form.save_rect()); // shows the field that is wrong
    EXPECT_EQ(form.result(), Result::Editing);
    EXPECT_FALSE(form.key(Key::Return)); // already there
    EXPECT_EQ(form.result(), Result::Editing);
}

TEST(SettingsFormTest, a_failed_write_is_shown_and_editing_goes_on)
{
    SettingsForm form = make();
    form.key(Key::Return);
    ASSERT_EQ(form.result(), Result::Saved);

    form.reject("Not saved: disk is full");

    EXPECT_EQ(form.result(), Result::Editing);
    EXPECT_EQ(form.status(), "Not saved: disk is full");
    // the next edit takes the message away
    form.type("x");
    EXPECT_TRUE(form.status().empty());
    form.reject("again");
    form.key(Key::Back);
    EXPECT_TRUE(form.status().empty());
}

TEST(SettingsFormTest, escape_and_cancel_give_up)
{
    SettingsForm escape = make();
    EXPECT_TRUE(escape.key(Key::Escape));
    EXPECT_EQ(escape.result(), Result::Cancelled);

    SettingsForm cancel = make();
    EXPECT_TRUE(click(cancel, cancel.cancel_rect()));
    EXPECT_EQ(cancel.result(), Result::Cancelled);
}

TEST(SettingsFormTest, the_wheel_does_nothing_in_the_form)
{
    SettingsForm form = make();

    EXPECT_FALSE(form.wheel(1));
}

// The list of fonts

TEST(SettingsFormTest, the_choose_button_opens_the_list_at_the_current_font)
{
    SettingsForm form = make(V("gamma", "xterm -e", "1")); // another case

    EXPECT_TRUE(click(form, form.choose_rect()));

    EXPECT_EQ(form.view(), View::Picker);
    EXPECT_EQ(form.families().size(), families.size());
    EXPECT_EQ(form.families()[form.selected()], "Gamma");
    EXPECT_TRUE(form.query().empty());
}

TEST(SettingsFormTest, the_list_starts_at_the_top_for_a_font_that_is_not_there)
{
    SettingsForm form = make(V("Nothing", "xterm -e", "1"));

    form.open_picker();

    EXPECT_EQ(form.selected(), 0u);
}

TEST(SettingsFormTest, down_in_the_font_field_opens_the_list)
{
    SettingsForm form = make();

    EXPECT_TRUE(form.key(Key::Down));

    EXPECT_EQ(form.view(), View::Picker);
}

TEST(SettingsFormTest, typing_searches_the_families_ignoring_the_case)
{
    SettingsForm form = make();
    form.open_picker();

    EXPECT_TRUE(form.type("MONO"));

    EXPECT_EQ(form.query(), "MONO");
    EXPECT_EQ(form.families(), (Strings{"Beta Mono", "Delta Mono"}));
    EXPECT_EQ(form.selected(), 0u);
    // the font of the form is not touched by the search
    EXPECT_EQ(form.text(Field::Font), "Gamma");
}

TEST(SettingsFormTest, backspace_shortens_the_search_and_escape_clears_it)
{
    SettingsForm form = make();
    form.open_picker();
    form.type("mo");

    EXPECT_TRUE(form.key(Key::Back));
    EXPECT_EQ(form.query(), "m");
    EXPECT_TRUE(form.key(Key::Escape)); // clears the search first
    EXPECT_TRUE(form.query().empty());
    EXPECT_EQ(form.view(), View::Picker);
    EXPECT_EQ(form.families().size(), families.size());
    EXPECT_FALSE(form.key(Key::Back)); // nothing to delete
}

TEST(SettingsFormTest, escape_goes_back_and_leaves_the_font_as_it_was)
{
    SettingsForm form = make();
    form.open_picker();
    form.key(Key::Down);

    EXPECT_TRUE(form.key(Key::Escape));

    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.text(Field::Font), "Gamma");
    EXPECT_EQ(form.result(), Result::Editing);
}

TEST(SettingsFormTest, return_takes_the_selected_family_into_the_form)
{
    SettingsForm form = make();
    form.open_picker();
    form.type("zet");

    EXPECT_TRUE(form.key(Key::Return));

    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.text(Field::Font), "Zeta");
    EXPECT_EQ(form.focus(), Field::Font);
    EXPECT_EQ(form.result(), Result::Editing);
}

TEST(SettingsFormTest, return_in_a_search_without_a_result_keeps_the_font)
{
    SettingsForm form = make();
    form.open_picker();
    form.type("no such family");

    EXPECT_TRUE(form.families().empty());
    EXPECT_FALSE(form.key(Key::Down));
    form.key(Key::Return);

    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.text(Field::Font), "Gamma");
}

TEST(SettingsFormTest, a_click_on_a_row_selects_it_and_select_takes_it)
{
    SettingsForm form = make();
    form.open_picker();

    EXPECT_TRUE(click(form, form.row_rect(form.first() + 1)));

    EXPECT_EQ(form.view(), View::Picker);
    EXPECT_EQ(form.preview_family(), "Beta Mono");
    EXPECT_TRUE(click(form, form.save_rect()));
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.text(Field::Font), "Beta Mono");
}

TEST(SettingsFormTest, a_click_outside_of_the_rows_does_nothing)
{
    SettingsForm form = make();
    form.open_picker();

    // between the search field and the first row
    form.press(10, form.search_rect().y + form.search_rect().height + 3);
    EXPECT_FALSE(form.release(10, form.search_rect().y +
                                          form.search_rect().height + 3));
    // under the last row of a short list
    form.type("zeta");
    EXPECT_FALSE(click(form, form.row_rect(2)));
    EXPECT_EQ(form.view(), View::Picker);
}

TEST(SettingsFormTest, the_keys_move_the_selection_and_keep_it_in_view)
{
    SettingsForm form = make(V("Gamma", "xterm -e", "1"));
    form.resize(500, 160); // few rows
    form.open_picker();
    const size_t rows = form.visible_rows();
    ASSERT_LT(rows, families.size());

    EXPECT_TRUE(form.key(Key::Home));
    EXPECT_EQ(form.selected(), 0u);
    EXPECT_FALSE(form.key(Key::Up)); // already the first
    EXPECT_FALSE(form.key(Key::Home));
    EXPECT_TRUE(form.key(Key::Down));
    EXPECT_EQ(form.selected(), 1u);
    EXPECT_TRUE(form.key(Key::PageDown));
    EXPECT_EQ(form.selected(), 1u + rows);
    EXPECT_LE(form.selected(), form.first() + rows - 1);
    EXPECT_TRUE(form.key(Key::PageUp));
    EXPECT_EQ(form.selected(), 1u);
    EXPECT_TRUE(form.key(Key::End));
    EXPECT_EQ(form.selected(), families.size() - 1);
    EXPECT_EQ(form.first(), families.size() - rows);
    EXPECT_FALSE(form.key(Key::Down)); // already the last
    EXPECT_TRUE(form.key(Key::Up));
    EXPECT_EQ(form.selected(), families.size() - 2);
    for (size_t i = 0; i < families.size(); ++i) {
        form.key(Key::PageUp); // the first page goes to the first row
    }
    EXPECT_EQ(form.selected(), 0u);
    EXPECT_EQ(form.first(), 0u);
}

TEST(SettingsFormTest, tab_goes_round_the_search_the_size_and_the_style)
{
    SettingsForm form = make();
    form.open_picker();
    EXPECT_EQ(form.pane(), Pane::Search);

    form.key(Key::Tab);
    EXPECT_EQ(form.pane(), Pane::Size);
    form.key(Key::Tab);
    EXPECT_EQ(form.pane(), Pane::Style);
    form.key(Key::Tab);
    EXPECT_EQ(form.pane(), Pane::Search);
    form.key(Key::BackTab);
    EXPECT_EQ(form.pane(), Pane::Style);
}

TEST(SettingsFormTest, the_wheel_scrolls_the_rows_but_not_the_selection)
{
    SettingsForm form = make();
    form.resize(500, 160);
    form.open_picker();
    form.key(Key::Home);
    const size_t last_first = families.size() - form.visible_rows();

    EXPECT_FALSE(form.wheel(-1)); // already at the top
    EXPECT_TRUE(form.wheel(1));
    EXPECT_GT(form.first(), 0u);
    EXPECT_EQ(form.selected(), 0u);
    EXPECT_TRUE(form.wheel(100)); // not further than the last page
    EXPECT_EQ(form.first(), last_first);
    EXPECT_FALSE(form.wheel(1));
    EXPECT_TRUE(form.wheel(-100));
    EXPECT_EQ(form.first(), 0u);
}

TEST(SettingsFormTest, the_rows_are_under_the_search_field_one_under_another)
{
    SettingsForm form = make();
    form.open_picker();

    const Rect search = form.search_rect();
    const Rect row0 = form.row_rect(0);
    const Rect row1 = form.row_rect(1);
    EXPECT_GE(row0.y, search.y + search.height);
    EXPECT_EQ(row1.y, row0.y + row0.height);
    // the rows after the first shown one are below it, scrolled ones above
    form.resize(500, 160);
    form.key(Key::End);
    EXPECT_LT(form.row_rect(0).y, 0);
}

TEST(SettingsFormTest, a_smaller_window_keeps_the_selection_in_view)
{
    SettingsForm form = make(V("Kappa", "xterm -e", "1"));
    form.open_picker();
    ASSERT_EQ(form.selected(), 9u);

    form.resize(500, 160);

    EXPECT_GE(form.selected(), form.first());
    EXPECT_LT(form.selected(), form.first() + form.visible_rows());
}

TEST(SettingsFormTest, opening_again_forgets_the_old_search)
{
    SettingsForm form = make();
    form.open_picker();
    form.type("zeta");
    form.key(Key::Return);

    form.open_picker();

    EXPECT_TRUE(form.query().empty());
    EXPECT_EQ(form.families()[form.selected()], "Zeta");
}

TEST(SettingsFormTest, a_list_without_fonts_can_be_opened_and_closed)
{
    SettingsForm form = make(V("Gamma", "xterm -e", "1"), {});

    form.open_picker();
    EXPECT_TRUE(form.families().empty());
    EXPECT_FALSE(form.wheel(1));
    EXPECT_FALSE(form.key(Key::Home));
    form.choose();

    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.text(Field::Font), "Gamma");
}

TEST(SettingsFormTest, a_click_under_the_last_whole_row_does_nothing)
{
    SettingsForm form = make();
    form.resize(500, 372); // two whole rows and a strip that is not a row
    form.open_picker();
    ASSERT_EQ(form.visible_rows(), 2u);

    const Rect strip = form.row_rect(form.first() + form.visible_rows());
    EXPECT_FALSE(click(form, {strip.x, strip.y, strip.width, 5}));
    EXPECT_EQ(form.view(), View::Picker);
}

// The cursor

TEST(SettingsFormTest, the_arrows_move_the_cursor_in_a_field)
{
    SettingsForm form = make(V("Gamma", "xterm -e", "1"));

    EXPECT_EQ(form.field(Field::Font).cursor(), 5u); // at the end
    EXPECT_TRUE(form.key(Key::Left));
    EXPECT_TRUE(form.key(Key::Left));
    EXPECT_EQ(form.field(Field::Font).cursor(), 3u);
    EXPECT_TRUE(form.type("--"));
    EXPECT_EQ(form.text(Field::Font), "Gam--ma");
    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.field(Field::Font).cursor(), 6u);
    EXPECT_TRUE(form.key(Key::Home));
    EXPECT_FALSE(form.key(Key::Left));
    EXPECT_FALSE(form.key(Key::Home));
    EXPECT_TRUE(form.key(Key::End));
    EXPECT_FALSE(form.key(Key::Right));
    EXPECT_FALSE(form.key(Key::End));
}

TEST(SettingsFormTest, delete_takes_the_character_after_the_cursor)
{
    SettingsForm form = make(V("Gamma", "xterm -e", "1"));

    EXPECT_FALSE(form.key(Key::Delete)); // at the end
    form.key(Key::Home);
    EXPECT_TRUE(form.key(Key::Delete));
    EXPECT_EQ(form.text(Field::Font), "amma");
    form.key(Key::Right);
    EXPECT_TRUE(form.key(Key::Back)); // before the cursor
    EXPECT_EQ(form.text(Field::Font), "mma");
}

TEST(SettingsFormTest, an_edit_takes_the_message_of_a_failed_write_away)
{
    SettingsForm form = make();
    form.reject("Not saved");
    form.key(Key::Delete); // at the end: nothing changes
    EXPECT_FALSE(form.status().empty());
    form.key(Key::Left); // a move is not an edit
    EXPECT_FALSE(form.status().empty());
    form.key(Key::Delete);
    EXPECT_TRUE(form.status().empty());
}

//! Every byte is 10 pixels wide
SettingsForm make_measured()
{
    SettingsForm form = make(V("Gamma", "xterm -e", "1"));
    form.set_measure([](const std::string& text) {
        return static_cast<int>(text.size()) * 10;
    });
    return form;
}

TEST(SettingsFormTest, a_click_puts_the_cursor_where_the_pointer_is)
{
    SettingsForm form = make_measured();
    form.set_section(SettingsForm::Section::Applications);
    const Rect r = form.field_rect(Field::Terminal);
    const int start = r.x + SettingsForm::Metrics().padding;

    // the nearest border: 22 is nearer to 20 (2 characters) than to 30
    form.press(start + 22, center_y(r));
    EXPECT_TRUE(form.release(start + 22, center_y(r)));
    EXPECT_EQ(form.focus(), Field::Terminal);
    EXPECT_EQ(form.field(Field::Terminal).cursor(), 2u);

    form.press(start + 26, center_y(r));
    form.release(start + 26, center_y(r));
    EXPECT_EQ(form.field(Field::Terminal).cursor(), 3u);

    // before the text and after it
    form.press(r.x + 1, center_y(r));
    form.release(r.x + 1, center_y(r));
    EXPECT_EQ(form.field(Field::Terminal).cursor(), 0u);
    form.press(r.x + r.width - 2, center_y(r));
    form.release(r.x + r.width - 2, center_y(r));
    EXPECT_EQ(form.field(Field::Terminal).cursor(), 8u);
}

TEST(SettingsFormTest, a_click_in_a_long_text_counts_the_shift_of_the_text)
{
    SettingsForm form = make_measured();
    const Rect r = form.field_rect(Field::Font);
    const int room = r.width - 2 * SettingsForm::Metrics().padding;
    // the text is longer than the field and the cursor is at its end
    form.type(std::string(static_cast<size_t>(room / 10 + 5), 'x'));
    const tiny::TextField& font = form.field(Field::Font);
    const int shift = form.shift(font, room);
    ASSERT_LT(shift, 0);

    const int start = r.x + SettingsForm::Metrics().padding + shift;
    form.press(start + 100, center_y(r));
    form.release(start + 100, center_y(r));

    EXPECT_EQ(form.field(Field::Font).cursor(), 10u);
}

TEST(SettingsFormTest, without_a_measure_the_text_does_not_shift)
{
    const SettingsForm form = make();

    EXPECT_EQ(form.shift(form.field(Field::Font), 10), 0);
}

TEST(SettingsFormTest, the_shift_keeps_the_cursor_in_the_field)
{
    SettingsForm form = make_measured(); // "Gamma", 50 pixels

    EXPECT_EQ(form.shift(form.field(Field::Font), 100), 0);
    EXPECT_EQ(form.shift(form.field(Field::Font), 30), -20);
    form.key(Key::Home);
    EXPECT_EQ(form.shift(form.field(Field::Font), 30), 0);
}

// The size, the style and the preview

namespace {

//! The styles of Beta Mono and Gamma
Strings styles_of(const std::string& family)
{
    if (family == "Gamma") {
        return {"Regular", "Bold", "Italic"};
    }
    if (family == "Beta Mono") {
        return {"Book"};
    }
    return {};
}

SettingsForm make_with_styles(const std::string& style = "")
{
    SettingsForm form({"Gamma", "xterm -e", "1", "12", style, "", "", ""},
                      families, SettingsForm::Metrics(), styles_of);
    form.resize(500, 600);
    form.set_section(SettingsForm::Section::Fonts);
    return form;
}

} // namespace

TEST(SettingsFormTest, the_form_has_the_size_and_the_style)
{
    SettingsForm form = make(
            {"Gamma", "xterm -e", "1", "14", "Bold", "", "", ""}, families);

    EXPECT_EQ(form.text(Field::Size), "14");
    EXPECT_EQ(form.text(Field::Style), "Bold");
    EXPECT_EQ(form.values().size, "14");
    EXPECT_EQ(form.values().style, "Bold");
    EXPECT_EQ(form.clean_values().size, "14");
}

TEST(SettingsFormTest, a_size_that_is_not_a_number_in_the_limits_is_a_problem)
{
    for (const char* size : {"", "3", "97", "big", "12pt"}) {
        const SettingsForm form =
                make({"Gamma", "xterm -e", "1", size, "", "", "", ""});
        EXPECT_FALSE(form.problem(Field::Size).empty()) << size;
    }
    for (const char* size : {"4", "9.5", " 12 ", "96"}) {
        const SettingsForm form =
                make({"Gamma", "xterm -e", "1", size, "", "", "", ""});
        EXPECT_TRUE(form.problem(Field::Size).empty()) << size;
    }
}

TEST(SettingsFormTest, the_style_may_be_empty_but_not_have_a_control_character)
{
    EXPECT_TRUE(make({"Gamma", "xterm -e", "1", "12", "", "", "", ""})
                        .problem(Field::Style)
                        .empty());
    EXPECT_FALSE(make({"Gamma", "xterm -e", "1", "12", "a\tb", "", "", ""})
                         .problem(Field::Style)
                         .empty());
}

TEST(SettingsFormTest, the_list_starts_with_the_size_and_the_style_of_the_form)
{
    SettingsForm form({"Gamma", "xterm -e", "1", "14", "Bold", "", "", ""},
                      families, SettingsForm::Metrics(), styles_of);
    form.resize(500, 600);

    form.open_picker();

    EXPECT_EQ(form.pane(), Pane::Search);
    EXPECT_EQ(form.size_field().text(), "14");
    EXPECT_EQ(form.pick_style(), "Bold");
    EXPECT_EQ(form.pick_styles(), (Strings{"Regular", "Bold", "Italic"}));
    EXPECT_EQ(form.preview_family(), "Gamma");
    EXPECT_EQ(form.preview_size(), 14.0);
}

TEST(SettingsFormTest, a_family_without_the_style_has_the_default_one)
{
    SettingsForm form = make_with_styles("Bold");
    form.open_picker();
    ASSERT_EQ(form.pick_style(), "Bold");

    form.type("beta"); // Beta Mono has only Book

    EXPECT_EQ(form.pick_styles(), (Strings{"Book"}));
    EXPECT_TRUE(form.pick_style().empty());
}

TEST(SettingsFormTest, a_family_that_has_no_styles_is_shown_with_the_default)
{
    SettingsForm form = make_with_styles();
    form.open_picker();

    form.type("zeta");

    EXPECT_TRUE(form.pick_styles().empty());
    EXPECT_TRUE(form.pick_style().empty());
}

TEST(SettingsFormTest, the_styles_of_a_family_are_asked_for_once)
{
    int asked = 0;
    SettingsForm form({"Gamma", "xterm -e", "1", "12", "", "", "", ""},
                      families, SettingsForm::Metrics(),
                      [&](const std::string&) -> Strings {
                          ++asked;
                          return {"Regular"};
                      });
    form.resize(500, 600);
    form.open_picker();
    const int after_open = asked;

    form.key(Key::Down);
    form.key(Key::Up);
    form.key(Key::Down);
    form.key(Key::Up);

    EXPECT_EQ(asked, after_open + 1); // the neighbor, once
}

TEST(SettingsFormTest, the_style_is_chosen_in_the_list_of_the_styles)
{
    SettingsForm form = make_with_styles();
    form.open_picker();
    form.key(Key::Tab);
    form.key(Key::Tab);
    ASSERT_EQ(form.pane(), Pane::Style);

    EXPECT_TRUE(form.key(Key::Down));
    EXPECT_EQ(form.pick_style(), "Regular");
    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.pick_style(), "Bold");
    EXPECT_TRUE(form.key(Key::Down));
    EXPECT_EQ(form.pick_style(), "Italic");
    EXPECT_TRUE(form.key(Key::Down)); // round to the default
    EXPECT_TRUE(form.pick_style().empty());
    EXPECT_TRUE(form.key(Key::Up)); // and back
    EXPECT_EQ(form.pick_style(), "Italic");
    EXPECT_TRUE(form.key(Key::Left));
    EXPECT_EQ(form.pick_style(), "Bold");
    EXPECT_FALSE(form.key(Key::Delete)); // nothing to edit
    EXPECT_FALSE(form.type("x"));
}

TEST(SettingsFormTest, a_click_on_the_style_takes_the_next_one)
{
    SettingsForm form = make_with_styles();
    form.open_picker();

    EXPECT_TRUE(click(form, form.style_rect()));
    EXPECT_EQ(form.pane(), Pane::Style);
    EXPECT_EQ(form.pick_style(), "Regular");
    click(form, form.style_rect());
    EXPECT_EQ(form.pick_style(), "Bold");
}

TEST(SettingsFormTest, a_style_box_without_choices_stays_default)
{
    SettingsForm form = make_with_styles();
    form.open_picker();
    form.type("zeta");

    EXPECT_FALSE(click(form, form.style_rect()));
    EXPECT_TRUE(form.pick_style().empty());
}

TEST(SettingsFormTest, up_and_down_change_the_size_in_the_size_field)
{
    SettingsForm form = make_with_styles();
    form.open_picker();
    form.key(Key::Tab);
    ASSERT_EQ(form.pane(), Pane::Size);

    EXPECT_TRUE(form.key(Key::Up));
    EXPECT_EQ(form.size_field().text(), "13");
    EXPECT_TRUE(form.key(Key::Down));
    EXPECT_TRUE(form.key(Key::Down));
    EXPECT_EQ(form.size_field().text(), "11");
    EXPECT_EQ(form.preview_size(), 11.0);
    // the family is not changed by it
    EXPECT_EQ(form.preview_family(), "Gamma");
}

TEST(SettingsFormTest, the_size_stays_in_the_limits)
{
    SettingsForm form = make_with_styles();
    form.open_picker();
    form.key(Key::Tab);
    form.key(Key::Home);
    form.key(Key::Delete);
    form.key(Key::Delete);
    form.type("96");

    EXPECT_FALSE(form.key(Key::Up));
    EXPECT_EQ(form.size_field().text(), "96");
    form.key(Key::Home);
    form.key(Key::Delete);
    form.key(Key::Delete);
    form.type("4");
    EXPECT_FALSE(form.key(Key::Down));
    EXPECT_EQ(form.size_field().text(), "4");
}

TEST(SettingsFormTest, a_wrong_size_steps_from_the_size_of_the_form)
{
    SettingsForm form = make_with_styles();
    form.open_picker();
    form.key(Key::Tab);
    form.key(Key::Back);
    form.key(Key::Back); // empty
    ASSERT_FALSE(form.pick_problem().empty());
    EXPECT_EQ(form.preview_size(), 12.0);

    EXPECT_TRUE(form.key(Key::Up));

    EXPECT_EQ(form.size_field().text(), "13");
    EXPECT_TRUE(form.pick_problem().empty());
}

TEST(SettingsFormTest, only_a_number_is_typed_into_the_size)
{
    SettingsForm form = make_with_styles();
    form.open_picker();
    form.key(Key::Tab);
    form.key(Key::End);

    EXPECT_FALSE(form.type("pt"));
    EXPECT_TRUE(form.type("a.5b"));

    EXPECT_EQ(form.size_field().text(), "12.5");
    EXPECT_EQ(form.preview_size(), 12.5);
}

TEST(SettingsFormTest, the_size_has_a_cursor_too)
{
    SettingsForm form = make_with_styles();
    form.open_picker();
    form.key(Key::Tab);

    form.key(Key::Left);
    form.type("0");

    EXPECT_EQ(form.size_field().text(), "102");
    // the page keys still scroll the list
    EXPECT_TRUE(form.key(Key::PageDown));
}

TEST(SettingsFormTest, a_click_on_the_size_puts_the_cursor_there)
{
    SettingsForm form = make_with_styles();
    form.set_measure([](const std::string& text) {
        return static_cast<int>(text.size()) * 10;
    });
    form.open_picker();
    const Rect r = form.size_rect();

    form.press(r.x + SettingsForm::Metrics().padding + 11, center_y(r));
    form.release(r.x + SettingsForm::Metrics().padding + 11, center_y(r));

    EXPECT_EQ(form.pane(), Pane::Size);
    EXPECT_EQ(form.size_field().cursor(), 1u);
}

TEST(SettingsFormTest, the_search_has_a_cursor_too)
{
    SettingsForm form = make_with_styles();
    form.set_measure([](const std::string& text) {
        return static_cast<int>(text.size()) * 10;
    });
    form.open_picker();
    form.type("eta");
    ASSERT_EQ(form.families().size(), 4u); // Beta Mono, Zeta, Eta, Theta

    form.key(Key::Left);
    form.key(Key::Left);
    form.type("x"); // "exta": nothing matches
    EXPECT_TRUE(form.families().empty());
    form.key(Key::Back); // "eta" again
    EXPECT_FALSE(form.families().empty());
    form.key(Key::Home); // Home goes to the first family, not in the text
    EXPECT_EQ(form.query(), "eta");

    const Rect r = form.search_rect();
    form.press(r.x + SettingsForm::Metrics().padding + 11, center_y(r));
    form.release(r.x + SettingsForm::Metrics().padding + 11, center_y(r));
    EXPECT_EQ(form.search_field().cursor(), 1u);
}

TEST(SettingsFormTest, select_takes_the_family_the_size_and_the_style)
{
    SettingsForm form = make_with_styles();
    form.open_picker();
    form.type("gam");
    form.key(Key::Tab);
    form.key(Key::Up);
    form.key(Key::Tab);
    form.key(Key::Right);
    form.key(Key::Right);

    EXPECT_TRUE(form.key(Key::Return));

    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.text(Field::Font), "Gamma");
    EXPECT_EQ(form.text(Field::Size), "13");
    EXPECT_EQ(form.text(Field::Style), "Bold");
}

TEST(SettingsFormTest, cancel_leaves_the_size_and_the_style_as_they_were)
{
    SettingsForm form = make_with_styles();
    form.open_picker();
    form.key(Key::Tab);
    form.key(Key::Up);
    form.key(Key::Tab);
    form.key(Key::Right);

    EXPECT_TRUE(click(form, form.cancel_rect()));

    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.result(), Result::Editing);
    EXPECT_EQ(form.text(Field::Size), "12");
    EXPECT_TRUE(form.text(Field::Style).empty());
    // Escape does the same
    form.open_picker();
    form.key(Key::Tab);
    form.key(Key::Up);
    form.key(Key::Escape);
    EXPECT_EQ(form.text(Field::Size), "12");
}

TEST(SettingsFormTest, select_waits_for_a_right_size)
{
    SettingsForm form = make_with_styles();
    form.open_picker();
    form.key(Key::Tab);
    form.key(Key::Back);
    form.key(Key::Back);

    form.key(Key::Return);
    EXPECT_EQ(form.view(), View::Picker);
    EXPECT_FALSE(click(form, form.save_rect()) && form.view() == View::Form);
    EXPECT_EQ(form.view(), View::Picker);
    EXPECT_FALSE(form.choose());
}

TEST(SettingsFormTest, the_preview_is_over_the_controls_and_under_the_list)
{
    const SettingsForm form = make_with_styles();

    const Rect preview = form.preview_rect();
    const Rect size = form.size_rect();
    const Rect style = form.style_rect();
    EXPECT_LT(preview.y + preview.height, size.y);
    EXPECT_EQ(size.y, style.y);
    EXPECT_LT(size.x + size.width, form.style_label_rect().x);
    EXPECT_LT(form.style_label_rect().x, style.x);
    EXPECT_EQ(form.size_label_rect().y, size.y);
    EXPECT_LT(size.y + size.height, form.save_rect().y);
    EXPECT_NE(std::string(SettingsForm::preview_text()).find("Lorem ipsum"),
              std::string::npos);
    // the last row of the list is over the preview
    SettingsForm list = make_with_styles();
    list.open_picker();
    const Rect last = list.row_rect(list.first() + list.visible_rows() - 1);
    EXPECT_LE(last.y + last.height, preview.y);
}

namespace {

SettingsForm::Values with_rendering(const char* antialias, const char* hinting,
                                    const char* rgba)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.antialias = antialias;
    v.hinting = hinting;
    v.rgba = rgba;
    return v;
}

} // namespace

TEST(SettingsFormTest, the_rendering_of_text_has_choices_under_the_fields)
{
    SettingsForm form = make(with_rendering("yes", "slight", "rgb"));
    form.resize(500, form.form_height()); // the Appearance has the most rows

    EXPECT_TRUE(SettingsForm::is_choice(Field::Antialias));
    EXPECT_TRUE(SettingsForm::is_choice(Field::Hinting));
    EXPECT_TRUE(SettingsForm::is_choice(Field::Rgba));
    EXPECT_TRUE(SettingsForm::is_choice(Field::Scale));
    const auto v = form.values();
    EXPECT_EQ(v.antialias, "yes");
    EXPECT_EQ(v.hinting, "slight");
    EXPECT_EQ(v.rgba, "rgb");
    EXPECT_EQ(form.choice_label(Field::Antialias), "On");
    EXPECT_EQ(form.choice_label(Field::Hinting), "Slight");
    EXPECT_EQ(form.choice_label(Field::Rgba), "RGB");
    EXPECT_EQ(form.clean_values().rgba, "rgb");
    EXPECT_GT(form.field_rect(Field::Antialias).y,
              form.field_rect(Field::Font).y);
    EXPECT_GT(form.message_rect().y, form.field_rect(Field::WallpaperMode).y);
    EXPECT_EQ(SettingsForm::xft_option(Field::Hinting),
              tiny::wm::XftOption::Hinting);
    EXPECT_EQ(SettingsForm::xft_option(Field::Antialias),
              tiny::wm::XftOption::Antialias);
}

TEST(SettingsFormTest, a_value_that_is_not_set_is_the_default)
{
    const SettingsForm form = make();

    EXPECT_EQ(form.choice_label(Field::Antialias), "Default");
    EXPECT_TRUE(form.problem().empty());
}

TEST(SettingsFormTest, a_value_that_is_not_offered_is_a_problem_and_is_shown)
{
    const SettingsForm form = make(with_rendering("maybe", "", ""));

    EXPECT_FALSE(form.problem(Field::Antialias).empty());
    EXPECT_EQ(form.problem(), form.problem(Field::Antialias));
    EXPECT_EQ(form.choice_label(Field::Antialias), "maybe");
}

TEST(SettingsFormTest, the_arrows_go_through_the_values_of_a_choice)
{
    SettingsForm form = make();
    focus_on(form, Field::Antialias);

    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.text(Field::Antialias), "yes");
    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.text(Field::Antialias), "no");
    EXPECT_TRUE(form.key(Key::Right)); // round to the default
    EXPECT_EQ(form.text(Field::Antialias), "");
    EXPECT_TRUE(form.key(Key::Left)); // and back
    EXPECT_EQ(form.text(Field::Antialias), "no");
    EXPECT_EQ(form.focus(), Field::Antialias);
}

TEST(SettingsFormTest, space_goes_to_the_next_value_and_other_text_is_ignored)
{
    SettingsForm form = make();
    focus_on(form, Field::Hinting);

    EXPECT_TRUE(form.type(" "));
    EXPECT_EQ(form.text(Field::Hinting), "none");
    EXPECT_FALSE(form.type("x"));
    EXPECT_EQ(form.text(Field::Hinting), "none");
}

TEST(SettingsFormTest, backspace_and_delete_put_a_choice_back_to_the_default)
{
    SettingsForm form = make(with_rendering("", "", "bgr"));
    focus_on(form, Field::Rgba);

    form.reject("Not saved: nope");
    EXPECT_TRUE(form.key(Key::Back));
    EXPECT_EQ(form.text(Field::Rgba), "");
    EXPECT_TRUE(form.status().empty());
    EXPECT_FALSE(form.key(Key::Delete)); // nothing to change
    EXPECT_FALSE(form.key(Key::Home));
    EXPECT_FALSE(form.key(Key::End));
}

TEST(SettingsFormTest, a_click_goes_on_in_the_right_half_and_back_in_the_left)
{
    SettingsForm form = make();
    const Rect r = form.field_rect(Field::Rgba);

    EXPECT_TRUE(click(form, {center_x(r), r.y, r.width / 2, r.height}));
    EXPECT_EQ(form.focus(), Field::Rgba);
    EXPECT_EQ(form.text(Field::Rgba), "none");
    EXPECT_TRUE(click(form, {center_x(r), r.y, r.width / 2, r.height}));
    EXPECT_EQ(form.text(Field::Rgba), "rgb");
    EXPECT_TRUE(click(form, {r.x, r.y, r.width / 2, r.height}));
    EXPECT_EQ(form.text(Field::Rgba), "none");
}

TEST(SettingsFormTest, a_choice_that_was_changed_clears_the_failed_write)
{
    SettingsForm form = make();
    form.reject("Not saved: nope");
    focus_on(form, Field::Antialias);

    form.key(Key::Right);

    EXPECT_TRUE(form.status().empty());
}

namespace {

SettingsForm::Values with_wallpaper(const char* file, const char* mode)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.wallpaper = file;
    v.wallpaper_mode = mode;
    return v;
}

} // namespace

TEST(SettingsFormTest, the_wallpaper_is_a_path_and_a_choice_of_the_placement)
{
    SettingsForm form = make(with_wallpaper("~/a.jpg", "tile"));

    EXPECT_FALSE(SettingsForm::is_choice(Field::Wallpaper));
    EXPECT_TRUE(SettingsForm::is_choice(Field::WallpaperMode));
    EXPECT_EQ(form.values().wallpaper, "~/a.jpg");
    EXPECT_EQ(form.values().wallpaper_mode, "tile");
    EXPECT_EQ(form.choice_label(Field::WallpaperMode), "Tile");
    EXPECT_EQ(SettingsForm::section_of(Field::Wallpaper),
              SettingsForm::Section::Appearance);
    EXPECT_EQ(SettingsForm::section_of(Field::WallpaperMode),
              SettingsForm::Section::Appearance);

    // the arrows go through fill (""), center and tile
    focus_on(form, Field::WallpaperMode);
    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::WallpaperMode), "");
    EXPECT_EQ(form.choice_label(Field::WallpaperMode), "Fill");
    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::WallpaperMode), "center");
    form.key(Key::Left);
    form.key(Key::Left);
    EXPECT_EQ(form.text(Field::WallpaperMode), "tile");
}

TEST(SettingsFormTest, the_path_of_the_wallpaper_is_typed)
{
    SettingsForm form = make(with_wallpaper("", ""));

    focus_on(form, Field::Wallpaper);
    EXPECT_TRUE(form.type("/p/a.png"));
    EXPECT_EQ(form.clean_values().wallpaper, "/p/a.png");
    EXPECT_TRUE(form.problem().empty());
}

TEST(SettingsFormTest, a_path_with_a_line_break_cannot_be_saved)
{
    SettingsForm form = make(with_wallpaper("/a\nb", ""));

    EXPECT_FALSE(form.problem(Field::Wallpaper).empty());
    EXPECT_FALSE(form.problem().empty());
    form = make(with_wallpaper("pics/a.png", ""));
    EXPECT_FALSE(form.problem(Field::Wallpaper).empty());
    form = make(with_wallpaper("", "stretch"));
    EXPECT_FALSE(form.problem(Field::WallpaperMode).empty());
    EXPECT_FALSE(form.problem().empty());
}

TEST(SettingsFormTest, a_click_on_the_placement_steps_through_the_values)
{
    SettingsForm form = make(with_wallpaper("", ""));
    form.resize(500, form.form_height());
    form.set_section(SettingsForm::Section::Appearance);

    const Rect r = form.field_rect(Field::WallpaperMode);
    form.press(r.x + r.width - 2, r.y + 2);
    EXPECT_TRUE(form.release(r.x + r.width - 2, r.y + 2));
    EXPECT_EQ(form.focus(), Field::WallpaperMode);
    EXPECT_EQ(form.text(Field::WallpaperMode), "center");
}

// The sections

TEST(SettingsFormSectionTest, the_form_starts_in_the_first_section)
{
    const SettingsForm form(V("Gamma", "xterm -e", "1"), families,
                            SettingsForm::Metrics());

    EXPECT_EQ(form.section(), SettingsForm::Section::Appearance);
    EXPECT_EQ(form.focus(), Field::Theme);
}

TEST(SettingsFormSectionTest, every_field_is_in_one_section)
{
    using Section = SettingsForm::Section;
    size_t count = 0;
    for (const Section section :
         {Section::Appearance, Section::Fonts, Section::PanelDock,
          Section::Displays, Section::Power, Section::Security,
          Section::Applications, Section::Session, Section::Keyboard}) {
        for (const Field f : SettingsForm::section_fields(section)) {
            EXPECT_EQ(SettingsForm::section_of(f), section);
            ++count;
        }
    }
    EXPECT_EQ(count, 51u);
}

TEST(SettingsFormSectionTest, the_sections_go_from_the_look_to_the_system)
{
    using Section = SettingsForm::Section;
    const std::vector<Section> order = {
            Section::Appearance,   Section::Fonts,    Section::PanelDock,
            Section::Displays,     Section::Keyboard, Section::Power,
            Section::Applications, Section::Session,  Section::Security,
            Section::Plugins};
    ASSERT_EQ(order.size(), SettingsForm::section_count);
    for (size_t i = 0; i < order.size(); ++i) {
        EXPECT_EQ(static_cast<size_t>(order[i]), i) << i;
    }
}

TEST(SettingsFormSectionTest, every_section_has_its_own_icon)
{
    std::set<std::string> names;
    for (size_t i = 0; i < SettingsForm::section_count; ++i) {
        const char* icon = SettingsForm::section_icon(
                static_cast<SettingsForm::Section>(i));
        ASSERT_NE(icon, nullptr);
        EXPECT_NE(*icon, '\0');
        names.insert(icon);
    }
    EXPECT_EQ(names.size(), SettingsForm::section_count);
    EXPECT_STREQ(SettingsForm::section_icon(SettingsForm::Section::Plugins),
                 "application-x-addon");
}

TEST(SettingsFormSectionTest, the_sections_have_names)
{
    using Section = SettingsForm::Section;
    EXPECT_STREQ(SettingsForm::section_title(Section::Fonts), "Fonts");
    EXPECT_STREQ(SettingsForm::section_title(Section::Appearance),
                 "Appearance");
    EXPECT_STREQ(SettingsForm::section_title(Section::Applications),
                 "Applications");
    EXPECT_STREQ(SettingsForm::section_title(Section::PanelDock),
                 "Panel & Dock");
    EXPECT_STREQ(SettingsForm::section_title(Section::Displays), "Displays");
    EXPECT_STREQ(SettingsForm::section_title(Section::Power), "Power");
    EXPECT_STREQ(SettingsForm::section_title(Section::Security), "Security");
    EXPECT_STREQ(SettingsForm::section_title(Section::Session), "Session");
}

TEST(SettingsFormSectionTest, a_click_on_an_item_of_the_panel_shows_its_section)
{
    SettingsForm form = make();

    EXPECT_TRUE(
            click(form, form.section_rect(SettingsForm::Section::PanelDock)));

    EXPECT_EQ(form.section(), SettingsForm::Section::PanelDock);
    EXPECT_EQ(form.focus(), Field::Dock);
    EXPECT_TRUE(click(form, form.field_rect(Field::ClockFormat)));
    EXPECT_EQ(form.focus(), Field::ClockFormat);
}

TEST(SettingsFormSectionTest, the_items_of_the_panel_are_one_under_another)
{
    const SettingsForm form = make();
    using Section = SettingsForm::Section;

    const Rect first = form.section_rect(Section::Appearance);
    const Rect second = form.section_rect(Section::Fonts);
    const Rect third = form.section_rect(Section::PanelDock);
    EXPECT_EQ(first.y + first.height, second.y);
    EXPECT_EQ(second.y + second.height, third.y);
    EXPECT_EQ(first.width, form.sidebar_rect().width);
}

TEST(SettingsFormSectionTest, ctrl_page_down_and_up_go_through_the_sections)
{
    SettingsForm form = make();
    using Section = SettingsForm::Section;

    ASSERT_EQ(form.section(), Section::Fonts); // where `make()` starts
    for (const Section next :
         {Section::PanelDock, Section::Displays, Section::Keyboard,
          Section::Power, Section::Applications, Section::Session,
          Section::Security, Section::Plugins, Section::Appearance,
          Section::Fonts}) {
        EXPECT_TRUE(form.key(Key::NextSection));
        EXPECT_EQ(form.section(), next);
    }
    EXPECT_TRUE(form.key(Key::PrevSection));
    EXPECT_EQ(form.section(), Section::Appearance); // round
    EXPECT_TRUE(form.key(Key::PrevSection));
    EXPECT_EQ(form.section(), Section::Plugins);
}

TEST(SettingsFormSectionTest, a_section_puts_the_focus_on_its_first_field)
{
    SettingsForm form = make();

    form.set_section(SettingsForm::Section::Appearance);
    EXPECT_EQ(form.focus(), Field::Theme);
    form.set_section(SettingsForm::Section::Appearance); // the same one
    form.key(Key::Tab);
    form.set_section(SettingsForm::Section::Appearance);
    EXPECT_NE(form.focus(), Field::Theme); // not moved again
}

TEST(SettingsFormSectionTest, the_button_that_opens_the_fonts_is_in_the_fonts)
{
    SettingsForm form = make();
    const Rect choose = form.choose_rect();
    form.set_section(SettingsForm::Section::Appearance);

    // the place is a field of the other section, not the button
    form.press(center_x(choose), center_y(choose));
    form.release(center_x(choose), center_y(choose));

    EXPECT_EQ(form.view(), View::Form);
}

TEST(SettingsFormSectionTest, saving_with_a_problem_shows_the_field_with_it)
{
    SettingsForm form = make(V("Gamma", "xterm -e", "big"));

    EXPECT_TRUE(form.key(Key::Return));

    EXPECT_EQ(form.result(), Result::Editing);
    EXPECT_EQ(form.section(), SettingsForm::Section::Displays);
    EXPECT_EQ(form.focus(), Field::Scale);
}

TEST(SettingsFormSectionTest, the_list_of_fonts_returns_to_the_fonts)
{
    SettingsForm form = make();
    form.open_picker();

    form.close_picker();

    EXPECT_EQ(form.section(), SettingsForm::Section::Fonts);
    EXPECT_EQ(form.focus(), Field::Font);
}

TEST(SettingsFormSectionTest, the_form_is_as_high_as_the_longest_section)
{
    SettingsForm form = make();
    form.resize(500, form.form_height());

    const Rect last = form.field_rect(Field::Rgba);
    EXPECT_GT(form.message_rect().y, last.y + last.height);
}

// The clock and the dock

TEST(SettingsFormClockDockTest, the_values_come_from_the_start)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.clock_format = "%R";
    v.dock = "on";
    const SettingsForm form = make(v);

    EXPECT_EQ(form.values().clock_format, "%R");
    EXPECT_EQ(form.values().dock, "on");
    EXPECT_EQ(form.choice_label(Field::Dock), "On");
    EXPECT_TRUE(SettingsForm::is_choice(Field::Dock));
    EXPECT_FALSE(SettingsForm::is_choice(Field::ClockFormat));
}

TEST(SettingsFormClockDockTest, the_dock_hides_by_default)
{
    const SettingsForm form = make();

    EXPECT_EQ(form.choice_label(Field::Dock), "Auto-hide");
}

TEST(SettingsFormClockDockTest, the_arrows_go_through_the_modes_of_the_dock)
{
    SettingsForm form = make();
    focus_on(form, Field::Dock);

    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::Dock), "on");
    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::Dock), "off");
    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::Dock), "");
    form.key(Key::Left);
    EXPECT_EQ(form.text(Field::Dock), "off");
}

TEST(SettingsFormClockDockTest, a_wrong_mode_of_the_dock_is_a_problem)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.dock = "never";

    EXPECT_FALSE(make(v).problem(Field::Dock).empty());
    v.dock = "autohide"; // the file's name is not a value of the form
    EXPECT_FALSE(make(v).problem(Field::Dock).empty());
}

TEST(SettingsFormClockDockTest, the_format_of_the_clock_is_typed)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.clock_format = "";
    SettingsForm form = make(v);

    focus_on(form, Field::ClockFormat);
    EXPECT_TRUE(form.type("%a %R"));

    EXPECT_EQ(form.values().clock_format, "%a %R");
    EXPECT_TRUE(form.problem().empty());
}

TEST(SettingsFormClockDockTest, an_empty_format_means_no_clock_and_is_right)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.clock_format = "";

    EXPECT_TRUE(make(v).problem(Field::ClockFormat).empty());
}

TEST(SettingsFormClockDockTest, a_format_with_a_line_break_cannot_be_saved)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.clock_format = "%R\n%a";

    const SettingsForm form = make(v);

    EXPECT_FALSE(form.problem(Field::ClockFormat).empty());
    EXPECT_FALSE(form.problem().empty());
}

TEST(SettingsFormClockDockTest, the_blanks_of_the_format_are_kept)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.clock_format = " %R ";

    EXPECT_EQ(make(v).clean_values().clock_format, " %R ");
}

TEST(SettingsFormClockDockTest, some_fields_have_a_hint)
{
    EXPECT_NE(std::string(SettingsForm::hint(Field::ClockFormat)), "");
    EXPECT_NE(std::string(SettingsForm::hint(Field::Dock)), "");
    EXPECT_STREQ(SettingsForm::hint(Field::Size), "");
}

TEST(SettingsFormCursorTest, the_pointer_is_in_the_appearance_and_is_a_choice)
{
    EXPECT_EQ(SettingsForm::section_of(Field::CursorTheme),
              SettingsForm::Section::Appearance);
    EXPECT_EQ(SettingsForm::section_of(Field::CursorSize),
              SettingsForm::Section::Appearance);
    EXPECT_TRUE(SettingsForm::is_choice(Field::CursorTheme));
    EXPECT_TRUE(SettingsForm::is_choice(Field::CursorSize));
}

TEST(SettingsFormCursorTest, the_arrows_go_through_the_installed_themes)
{
    SettingsForm form = make();
    form.set_cursor_themes({"Adwaita", "Bibata"});
    focus_on(form, Field::CursorTheme);

    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.text(Field::CursorTheme), "Adwaita");
    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.text(Field::CursorTheme), "Bibata");
    EXPECT_TRUE(form.key(Key::Right)); // round to the system theme
    EXPECT_EQ(form.text(Field::CursorTheme), "");
    EXPECT_EQ(form.choice_label(Field::CursorTheme), "System default");
}

TEST(SettingsFormCursorTest, a_theme_of_the_file_that_is_not_installed_stays)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.cursor_theme = "Gone";
    SettingsForm form = make(v);
    form.set_cursor_themes({"Adwaita"});
    focus_on(form, Field::CursorTheme);

    EXPECT_EQ(form.choice_label(Field::CursorTheme), "Gone");
    EXPECT_TRUE(form.key(Key::Right)); // from the unknown one to the first
    EXPECT_EQ(form.text(Field::CursorTheme), "");
    EXPECT_TRUE(form.problem().empty());
}

TEST(SettingsFormGtkThemeTest, the_themes_are_in_the_applications_and_chosen)
{
    for (const Field f : {Field::GtkTheme, Field::GtkThemeDark}) {
        EXPECT_EQ(SettingsForm::section_of(f),
                  SettingsForm::Section::Applications);
        EXPECT_TRUE(SettingsForm::is_choice(f));
        EXPECT_STRNE(SettingsForm::hint(f), "");
    }
}

TEST(SettingsFormGtkThemeTest, the_default_is_adwaita_and_it_is_always_offered)
{
    SettingsForm form = make();

    EXPECT_EQ(form.text(Field::GtkTheme), "Adwaita");
    EXPECT_EQ(form.text(Field::GtkThemeDark), "Adwaita-dark");
    EXPECT_EQ(form.choice_label(Field::GtkThemeDark), "Adwaita-dark");
    // no theme is installed, so the list is the built-in theme and no empty one
    focus_on(form, Field::GtkThemeDark);
    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::GtkThemeDark), "Adwaita-dark");
}

TEST(SettingsFormGtkThemeTest, the_arrows_go_through_the_installed_themes)
{
    SettingsForm form = make();
    form.set_gtk_themes({"Adwaita", "adw-gtk3", "adw-gtk3-dark"});
    focus_on(form, Field::GtkTheme);

    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.text(Field::GtkTheme), "adw-gtk3");
    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.text(Field::GtkTheme), "adw-gtk3-dark");
    EXPECT_TRUE(form.key(Key::Right)); // round to the built-in one
    EXPECT_EQ(form.text(Field::GtkTheme), "Adwaita");
}

TEST(SettingsFormGtkThemeTest, a_theme_of_the_file_that_is_not_installed_stays)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.gtk_theme = "Gone";
    SettingsForm form = make(v);
    form.set_gtk_themes({"Alpha"});
    focus_on(form, Field::GtkTheme);

    EXPECT_EQ(form.choice_label(Field::GtkTheme), "Gone");
    EXPECT_TRUE(form.problem().empty());
    EXPECT_EQ(form.clean_values().gtk_theme, "Gone");
}

TEST(SettingsFormGtkThemeTest, delete_brings_a_theme_back_to_adwaita)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.gtk_theme = "Gone";
    v.gtk_theme_dark = "Gone-dark";
    SettingsForm form = make(v);
    focus_on(form, Field::GtkTheme);
    EXPECT_TRUE(form.key(Key::Delete));
    focus_on(form, Field::GtkThemeDark);
    EXPECT_TRUE(form.key(Key::Delete));

    EXPECT_EQ(form.text(Field::GtkTheme), "Adwaita");
    EXPECT_EQ(form.text(Field::GtkThemeDark), "Adwaita-dark");
}

TEST(SettingsFormGtkThemeTest, a_name_with_a_slash_is_a_problem)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.gtk_theme = "../x";
    v.gtk_theme_dark = "";

    EXPECT_FALSE(make(v).problem(Field::GtkTheme).empty());
    EXPECT_FALSE(make(v).problem(Field::GtkThemeDark).empty());
}

TEST(SettingsFormCursorTest, the_size_is_chosen_from_the_sizes)
{
    SettingsForm form = make();
    focus_on(form, Field::CursorSize);

    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.text(Field::CursorSize), "16");
    EXPECT_TRUE(form.key(Key::Left));
    EXPECT_EQ(form.text(Field::CursorSize), "");
    EXPECT_EQ(form.choice_label(Field::CursorSize), "System default");
}

TEST(SettingsFormScaleTest, the_scale_is_chosen_from_the_percents)
{
    SettingsForm form = make();
    focus_on(form, Field::Scale);

    EXPECT_EQ(form.text(Field::Scale), "1");
    EXPECT_EQ(form.choice_label(Field::Scale), "100 %");
    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.text(Field::Scale), "1.25");
    EXPECT_EQ(form.choice_label(Field::Scale), "125 %");
    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.text(Field::Scale), "1.5");
    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.text(Field::Scale), "2");
    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.choice_label(Field::Scale), "250 %");
    EXPECT_TRUE(form.problem(Field::Scale).empty());
    EXPECT_EQ(form.values().scale, "2.5");
}

TEST(SettingsFormScaleTest, a_scale_of_the_file_stays_choosable_in_percent)
{
    SettingsForm form = make(V("Gamma", "xterm -e", "1.75"));
    focus_on(form, Field::Scale);

    EXPECT_EQ(form.choice_label(Field::Scale), "175 %");
    EXPECT_TRUE(form.problem(Field::Scale).empty());
    EXPECT_TRUE(form.key(Key::Left)); // it is after the listed ones
    EXPECT_EQ(form.text(Field::Scale), "2.5");
}

TEST(SettingsFormScaleTest, another_spelling_of_a_listed_scale_is_not_doubled)
{
    SettingsForm form = make(V("Gamma", "xterm -e", "2.00"));
    focus_on(form, Field::Scale);

    EXPECT_EQ(form.choice_label(Field::Scale), "200 %");
    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.text(Field::Scale), "2.5");
    EXPECT_TRUE(form.key(Key::Left));
    EXPECT_EQ(form.text(Field::Scale), "2"); // the listed spelling
}

TEST(SettingsFormCursorTest, a_wrong_theme_or_size_cannot_be_saved)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.cursor_theme = "../x";
    v.cursor_size = "huge";

    const SettingsForm form = make(v);

    EXPECT_FALSE(form.problem(Field::CursorTheme).empty());
    EXPECT_FALSE(form.problem(Field::CursorSize).empty());
    EXPECT_TRUE(make(V("Gamma", "xterm -e", "1")).problem().empty());
}

TEST(SettingsFormCursorTest, the_values_come_back_clean)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.cursor_theme = " Adwaita ";
    v.cursor_size = "32";

    const auto clean = make(v).clean_values();

    EXPECT_EQ(clean.cursor_theme, "Adwaita");
    EXPECT_EQ(clean.cursor_size, "32");
}

TEST(SettingsFormSectionTest, a_wrong_field_in_the_same_section_gets_the_focus)
{
    SettingsForm form = make(V("Gamma", "xterm -e", "1"));
    form.set_section(SettingsForm::Section::Fonts);
    form.key(Key::Tab); // Size
    for (const char c : std::string("abc")) {
        form.type(std::string(1, c)); // a size that is not a number
    }
    form.key(Key::Up); // Font: focus away from the wrong field

    EXPECT_TRUE(form.key(Key::Return)); // changed, so it is painted again
    EXPECT_EQ(form.focus(), Field::Size);
    EXPECT_EQ(form.result(), Result::Editing);
}

TEST(SettingsFormSectionTest, the_thumbnail_of_the_wallpaper_is_over_its_path)
{
    const SettingsForm form = make();

    const Rect thumb = form.thumbnail_rect();
    const Rect scale = form.field_rect(Field::Scale);
    const Rect path = form.field_rect(Field::Wallpaper);
    EXPECT_GT(thumb.y, scale.y + scale.height);
    EXPECT_LT(thumb.y + thumb.height, path.y);
    EXPECT_EQ(thumb.x, path.x);
    EXPECT_GE(thumb.width, 1);
    EXPECT_GE(thumb.height, 1);
}

TEST(SettingsFormSectionTest,
     a_tiny_window_has_a_thumbnail_of_one_pixel_at_least)
{
    SettingsForm form = make();
    form.resize(0, 0);

    EXPECT_GE(form.thumbnail_rect().width, 1);
    EXPECT_GE(form.thumbnail_rect().height, 1);
}

// The monitors

TEST(SettingsFormScreensTest, the_values_come_from_the_start)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.primary_monitor = "2";
    v.secondary_monitor = "HDMI-1";
    v.monitor_placement = "right";
    const SettingsForm form = make(v);

    EXPECT_EQ(form.values().primary_monitor, "2");
    EXPECT_EQ(form.values().secondary_monitor, "HDMI-1");
    EXPECT_EQ(form.choice_label(Field::MonitorPlacement), "Right of primary");
    EXPECT_TRUE(SettingsForm::is_choice(Field::PrimaryMonitor));
    EXPECT_TRUE(SettingsForm::is_choice(Field::MonitorPlacement));
}

TEST(SettingsFormScreensTest, nothing_is_set_by_default)
{
    const SettingsForm form = make();

    EXPECT_EQ(form.values().primary_monitor, "");
    EXPECT_EQ(form.choice_label(Field::MonitorPlacement), "Keep");
    EXPECT_EQ(form.problem(), "");
}

TEST(SettingsFormScreensTest, the_arrows_go_through_the_places)
{
    SettingsForm form = make();
    focus_on(form, Field::MonitorPlacement);

    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::MonitorPlacement), "right");
    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::MonitorPlacement), "left");
    form.key(Key::Left);
    form.key(Key::Left);
    EXPECT_EQ(form.text(Field::MonitorPlacement), "");
    form.key(Key::Left);
    EXPECT_EQ(form.text(Field::MonitorPlacement), "below");
}

TEST(SettingsFormScreensTest,
     the_monitors_are_offered_with_their_names_and_sizes)
{
    SettingsForm form = make();
    form.set_monitors({{"DP-1", {0, 0, 1920, 1080}, false},
                       {"", {1920, 0, 1280, 1024}, true}});
    focus_on(form, Field::PrimaryMonitor);

    EXPECT_EQ(form.choice_label(Field::PrimaryMonitor), "Auto");
    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::PrimaryMonitor), "DP-1");
    EXPECT_EQ(form.choice_label(Field::PrimaryMonitor), "1: DP-1 1920x1080");
    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::PrimaryMonitor), "2"); // no output: the number
    EXPECT_EQ(form.choice_label(Field::PrimaryMonitor), "2: screen 1280x1024");
    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::PrimaryMonitor), ""); // round
    form.key(Key::Left);
    EXPECT_EQ(form.text(Field::PrimaryMonitor), "2");
}

TEST(SettingsFormScreensTest, a_setting_is_shown_as_the_monitor_it_names)
{
    const tiny::wm::Monitors monitors = {{"DP-1", {0, 0, 800, 600}, false},
                                         {"", {800, 0, 800, 600}, false}};

    EXPECT_EQ(SettingsForm::monitor_value(monitors, "auto"), "");
    EXPECT_EQ(SettingsForm::monitor_value(monitors, "1"), "DP-1");
    EXPECT_EQ(SettingsForm::monitor_value(monitors, "dp-1"), "DP-1");
    EXPECT_EQ(SettingsForm::monitor_value(monitors, "2"), "2");
    EXPECT_EQ(SettingsForm::monitor_value(monitors, "HDMI-3"), "HDMI-3");
}

TEST(SettingsFormScreensTest, wrong_values_are_a_problem)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.primary_monitor = "two monitors";
    EXPECT_FALSE(make(v).problem(Field::PrimaryMonitor).empty());
    v.secondary_monitor = "a b";
    EXPECT_FALSE(make(v).problem(Field::SecondaryMonitor).empty());
    v.monitor_placement = "diagonal";
    EXPECT_FALSE(make(v).problem(Field::MonitorPlacement).empty());
}

TEST(SettingsFormScreensTest, the_fields_have_hints)
{
    for (const Field f :
         SettingsForm::section_fields(SettingsForm::Section::Displays)) {
        EXPECT_NE(std::string(SettingsForm::hint(f)), "");
    }
}

TEST(SettingsFormScreensTest, a_click_on_the_section_shows_its_fields)
{
    SettingsForm form = make();

    EXPECT_TRUE(
            click(form, form.section_rect(SettingsForm::Section::Displays)));

    EXPECT_EQ(form.section(), SettingsForm::Section::Displays);
    EXPECT_EQ(form.focus(), Field::Scale); // the scale is the first one
    EXPECT_TRUE(click(form, form.field_rect(Field::MonitorPlacement)));
    EXPECT_EQ(form.text(Field::MonitorPlacement), "right");
}

TEST(SettingsFormScreensTest, the_form_is_high_enough_for_the_fields)
{
    SettingsForm form = make();
    form.set_section(SettingsForm::Section::Displays);
    form.resize(700, form.form_height());

    const Rect last = form.field_rect(Field::MonitorPlacement);
    EXPECT_LT(last.y + last.height, form.message_rect().y);
}

// The choices of the power

TEST(SettingsFormPowerTest, power_has_the_display_and_security_has_the_lock)
{
    EXPECT_EQ(SettingsForm::section_fields(SettingsForm::Section::Power),
              (std::vector<Field>{Field::DisplayOff, Field::DisplayDpms,
                                  Field::Commands}));
    EXPECT_EQ(SettingsForm::section_fields(SettingsForm::Section::Security),
              (std::vector<Field>{Field::LockDelay, Field::LockBeforeSleep,
                                  Field::LockStyle}));
}

TEST(SettingsFormPowerTest, the_fields_of_power_and_security_have_a_note)
{
    for (const Field f : {Field::DisplayOff, Field::LockDelay}) {
        EXPECT_NE(std::string(SettingsForm::note(f)), "");
    }
    EXPECT_STREQ(SettingsForm::note(Field::Font), "");
    EXPECT_TRUE(SettingsForm::section_has_notes(SettingsForm::Section::Power));
    EXPECT_TRUE(
            SettingsForm::section_has_notes(SettingsForm::Section::Security));
    EXPECT_FALSE(SettingsForm::section_has_notes(SettingsForm::Section::Fonts));
}

TEST(SettingsFormPowerTest, the_note_is_under_its_field_and_in_the_form)
{
    SettingsForm form = make();
    form.resize(500, form.form_height());

    for (const Field f : {Field::DisplayOff, Field::LockDelay}) {
        const Rect field = form.field_rect(f);
        const Rect note = form.note_rect(f);
        EXPECT_GE(note.y, field.y + field.height);
        EXPECT_EQ(note.x, field.x);
        EXPECT_LE(note.y + note.height, form.message_rect().y);
    }
}

// Clicks on the choices

TEST(SettingsFormPowerTest, a_click_on_the_choice_changes_it_and_opens_nothing)
{
    SettingsForm form = make();
    form.resize(500, form.form_height());
    form.set_section(SettingsForm::Section::Power);

    const Rect r = form.field_rect(Field::DisplayOff);
    EXPECT_TRUE(click(form, {r.x + r.width - 2, r.y + 2, 1, 1}));

    EXPECT_EQ(form.view(), View::Form); // not the list of fonts
    EXPECT_EQ(form.focus(), Field::DisplayOff);
    EXPECT_EQ(form.choice_label(Field::DisplayOff), "Never");
}

// The lock after the display

TEST(SettingsFormPowerTest, the_lock_delay_is_a_choice_of_the_security_section)
{
    EXPECT_EQ(SettingsForm::section_of(Field::LockDelay),
              SettingsForm::Section::Security);
    EXPECT_TRUE(SettingsForm::is_choice(Field::LockDelay));
    EXPECT_NE(std::string(SettingsForm::note(Field::LockDelay)), "");
}

TEST(SettingsFormPowerTest, never_is_the_first_choice_and_the_default)
{
    SettingsForm form = make();

    EXPECT_EQ(form.text(Field::LockDelay), "");
    EXPECT_EQ(form.choice_label(Field::LockDelay), "Never");
    EXPECT_EQ(form.problem(Field::LockDelay), "");
}

TEST(SettingsFormPowerTest, the_arrows_go_through_the_times_of_the_lock_delay)
{
    SettingsForm form = make();
    focus_on(form, Field::LockDelay);

    for (const char* label : {"Immediately", "1 minute", "2 minutes",
                              "5 minutes", "10 minutes", "30 minutes"}) {
        form.key(Key::Right);
        EXPECT_EQ(form.choice_label(Field::LockDelay), label);
    }
    form.key(Key::Right);
    EXPECT_EQ(form.choice_label(Field::LockDelay), "Never"); // round
}

TEST(SettingsFormPowerTest, a_delay_that_is_not_a_choice_is_a_problem)
{
    SettingsForm::Values values = V("Gamma", "xterm -e", "1");
    values.lock_delay = "3";
    const SettingsForm form = make(values);

    EXPECT_NE(form.problem(Field::LockDelay), "");
    EXPECT_NE(form.problem(), "");
}

TEST(SettingsFormPowerTest, the_lock_delay_is_kept_in_the_values_of_the_form)
{
    SettingsForm::Values values = V("Gamma", "xterm -e", "1");
    values.lock_delay = "30";
    const SettingsForm form = make(values);

    EXPECT_EQ(form.values().lock_delay, "30");
    EXPECT_EQ(form.clean_values().lock_delay, "30");
}

// The power saving of the display

TEST(SettingsFormPowerTest, the_display_off_is_a_choice_of_the_power_section)
{
    EXPECT_EQ(SettingsForm::section_of(Field::DisplayOff),
              SettingsForm::Section::Power);
    EXPECT_TRUE(SettingsForm::is_choice(Field::DisplayOff));
    EXPECT_NE(std::string(SettingsForm::note(Field::DisplayOff)), "");
}

TEST(SettingsFormPowerTest, dpms_is_a_choice_that_is_yes_by_default)
{
    EXPECT_EQ(SettingsForm::section_of(Field::DisplayDpms),
              SettingsForm::Section::Power);
    EXPECT_TRUE(SettingsForm::is_choice(Field::DisplayDpms));
    EXPECT_NE(std::string(SettingsForm::note(Field::DisplayDpms)), "");

    SettingsForm form = make();
    EXPECT_EQ(form.text(Field::DisplayDpms), "yes");
    EXPECT_EQ(form.choice_label(Field::DisplayDpms), "Yes");
    EXPECT_EQ(form.problem(Field::DisplayDpms), "");

    SettingsForm::Values values;
    values.display_dpms = "maybe";
    SettingsForm other = make(values);
    EXPECT_NE(other.problem(Field::DisplayDpms), "");
    values.display_dpms = "no";
    EXPECT_EQ(make(values).clean_values().display_dpms, "no");
}

TEST(SettingsFormSessionTest,
     autostart_and_the_question_are_choices_with_a_note)
{
    for (const Field f : {Field::SessionAutostart, Field::SessionConfirm}) {
        EXPECT_EQ(SettingsForm::section_of(f), SettingsForm::Section::Session);
        EXPECT_TRUE(SettingsForm::is_choice(f));
        EXPECT_NE(std::string(SettingsForm::note(f)), "");
    }
    EXPECT_TRUE(
            SettingsForm::section_has_notes(SettingsForm::Section::Session));
}

TEST(SettingsFormSessionTest,
     autostart_is_yes_and_confirm_no_by_default_and_both_take_yes_or_no)
{
    SettingsForm form = make();
    EXPECT_EQ(form.text(Field::SessionAutostart), "yes");
    EXPECT_EQ(form.choice_label(Field::SessionConfirm), "No");

    SettingsForm::Values values;
    values.session_confirm = "yes";
    EXPECT_EQ(make(values).clean_values().session_confirm, "yes");
    EXPECT_EQ(make(values).problem(Field::SessionConfirm), "");
    values.session_autostart = "maybe";
    EXPECT_NE(make(values).problem(Field::SessionAutostart), "");
}

TEST(SettingsFormSessionTest, the_note_of_the_question_says_what_it_is_not)
{
    // the programs are asked to close whatever the answer is
    EXPECT_NE(std::string(SettingsForm::note(Field::SessionConfirm))
                      .find("asked to close"),
              std::string::npos);
}

TEST(SettingsFormPowerTest, unchanged_is_the_first_choice_and_the_default)
{
    SettingsForm form = make();

    EXPECT_EQ(form.text(Field::DisplayOff), "");
    EXPECT_EQ(form.choice_label(Field::DisplayOff), "Unchanged");
    EXPECT_EQ(form.problem(Field::DisplayOff), "");
}

TEST(SettingsFormPowerTest, the_arrows_go_through_the_times_of_the_display)
{
    SettingsForm form = make();
    focus_on(form, Field::DisplayOff);

    for (const char* label : {"Never", "5 minutes", "10 minutes", "15 minutes",
                              "30 minutes", "1 hour"}) {
        form.key(Key::Right);
        EXPECT_EQ(form.choice_label(Field::DisplayOff), label);
    }
    form.key(Key::Right);
    EXPECT_EQ(form.choice_label(Field::DisplayOff), "Unchanged"); // round
}

TEST(SettingsFormPowerTest, a_display_time_that_is_not_a_choice_is_a_problem)
{
    SettingsForm::Values values = V("Gamma", "xterm -e", "1");
    values.display_off = "1";
    const SettingsForm form = make(values);

    EXPECT_NE(form.problem(Field::DisplayOff), "");
    EXPECT_NE(form.problem(), "");
}

TEST(SettingsFormPowerTest, the_display_time_is_kept_in_the_values_of_the_form)
{
    SettingsForm::Values values = V("Gamma", "xterm -e", "1");
    values.display_off = "never";
    const SettingsForm form = make(values);

    EXPECT_EQ(form.values().display_off, "never");
    EXPECT_EQ(form.clean_values().display_off, "never");
}

TEST(SettingsFormTest, a_click_on_any_field_goes_to_that_field)
{
    // every field has its own target: a field that was added and has none
    // would be taken for another control (the button that opens the fonts)
    using Section = SettingsForm::Section;
    SettingsForm form = make();
    form.resize(500, form.form_height());
    for (const Section section :
         {Section::Appearance, Section::Fonts, Section::PanelDock,
          Section::Displays, Section::Power, Section::Security,
          Section::Applications, Section::Session, Section::Keyboard}) {
        form.set_section(section);
        for (const Field f : SettingsForm::section_fields(section)) {
            const Rect r = SettingsForm::opens_list(f) ? form.button_rect(f)
                                                       : form.field_rect(f);
            EXPECT_TRUE(click(form, {r.x + 2, r.y + 2, 1, 1}));
            if (f == Field::SessionPrograms) { // it opens its list
                EXPECT_EQ(form.view(), View::Programs);
                form.close_programs(true);
            }
            if (f == Field::KeyboardLayouts) {
                EXPECT_EQ(form.view(), View::Layouts);
                form.close_layouts(true);
            }
            if (f == Field::KeyboardShortcuts) {
                EXPECT_EQ(form.view(), View::Shortcuts);
                form.close_shortcuts();
            }
            if (f == Field::Commands) {
                EXPECT_EQ(form.view(), View::Commands);
                form.close_commands(true);
            }
            EXPECT_EQ(form.view(), View::Form);
            EXPECT_EQ(form.focus(), f);
        }
    }
}

// The style of the theme, of the panel and of the dock

TEST(SettingsFormStyleTest, the_styles_are_choices_in_the_appearance)
{
    for (const Field f : {Field::Theme, Field::PanelStyle, Field::DockStyle,
                          Field::LauncherStyle}) {
        EXPECT_TRUE(SettingsForm::is_choice(f));
        EXPECT_EQ(SettingsForm::section_of(f),
                  SettingsForm::Section::Appearance);
    }
}

TEST(SettingsFormStyleTest, the_lock_style_is_a_choice_in_the_security)
{
    EXPECT_TRUE(SettingsForm::is_choice(Field::LockStyle));
    EXPECT_EQ(SettingsForm::section_of(Field::LockStyle),
              SettingsForm::Section::Security);

    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    EXPECT_EQ(make(v).choice_label(Field::LockStyle), "Follow the theme");
    v.lock_style = "light";
    EXPECT_EQ(make(v).clean_values().lock_style, "light");
    v.lock_style = "blue";
    EXPECT_FALSE(make(v).problem(Field::LockStyle).empty());
}

TEST(SettingsFormStyleTest, the_values_come_from_the_start)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.theme = "light";
    v.panel_style = "dark";
    v.dock_style = "light";
    const SettingsForm form = make(v);

    EXPECT_EQ(form.values().theme, "light");
    EXPECT_EQ(form.choice_label(Field::Theme), "Light");
    EXPECT_EQ(form.choice_label(Field::PanelStyle), "Dark");
    EXPECT_EQ(form.clean_values().dock_style, "light");
}

TEST(SettingsFormStyleTest, the_theme_is_dark_and_the_rest_follows_by_default)
{
    const SettingsForm form = make();

    EXPECT_EQ(form.choice_label(Field::Theme), "Dark");
    EXPECT_EQ(form.choice_label(Field::PanelStyle), "Follow the theme");
    EXPECT_EQ(form.choice_label(Field::DockStyle), "Follow the theme");
}

TEST(SettingsFormStyleTest, the_arrows_go_through_the_choices)
{
    SettingsForm form = make();
    focus_on(form, Field::PanelStyle);

    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::PanelStyle), "light");
    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::PanelStyle), "dark");
    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::PanelStyle), "");
}

TEST(SettingsFormStyleTest, the_style_can_follow_the_time_of_the_day)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.theme = "auto";
    v.light_from = "06:30";
    v.light_to = "20:00";
    SettingsForm form = make(v);

    EXPECT_TRUE(form.problem().empty());
    EXPECT_EQ(form.choice_label(Field::Theme), "Automatic");
    EXPECT_EQ(form.values().light_from, "06:30");
    EXPECT_EQ(form.values().light_to, "20:00");
    focus_on(form, Field::LightFrom);
    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::LightFrom), "07:00");
    EXPECT_TRUE(SettingsForm::is_choice(Field::LightTo));
}

TEST(SettingsFormStyleTest, the_times_of_the_day_are_there_by_default)
{
    const SettingsForm form = make();

    EXPECT_EQ(form.text(Field::LightFrom), "07:00");
    EXPECT_EQ(form.text(Field::LightTo), "19:00");
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.light_to = "7pm";
    EXPECT_FALSE(make(v).problem(Field::LightTo).empty());
}

TEST(SettingsFormStyleTest,
     the_same_time_for_the_light_and_the_dark_is_a_problem)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.light_from = "08:00";
    v.light_to = "08:00";
    EXPECT_FALSE(make(v).problem(Field::LightTo).empty());
    EXPECT_FALSE(make(v).problem().empty());
    v.light_to = "20:00";
    EXPECT_TRUE(make(v).problem().empty());
}

TEST(SettingsFormStyleTest, a_wrong_style_is_a_problem)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.theme = "dark"; // the file's name is not a value of the form
    EXPECT_FALSE(make(v).problem(Field::Theme).empty());
    v.theme = "";
    v.panel_style = "auto";
    EXPECT_FALSE(make(v).problem(Field::PanelStyle).empty());
    v.panel_style = "";
    v.dock_style = "blue";
    EXPECT_FALSE(make(v).problem(Field::DockStyle).empty());
    v.dock_style = "dark";
    EXPECT_TRUE(make(v).problem().empty());
}

TEST(SettingsFormStyleTest, the_bar_of_the_dock_is_set_next_to_its_style)
{
    EXPECT_TRUE(SettingsForm::is_choice(Field::DockBar));
    EXPECT_EQ(SettingsForm::section_of(Field::DockBar),
              SettingsForm::Section::Appearance);
    EXPECT_NE(std::string(SettingsForm::hint(Field::DockBar)), "");
    const SettingsForm form = make();
    EXPECT_EQ(form.choice_label(Field::DockBar), "Full height");
    EXPECT_LT(form.field_rect(Field::DockStyle).y,
              form.field_rect(Field::DockBar).y);
}

TEST(SettingsFormStyleTest, the_arrows_go_through_the_bar)
{
    SettingsForm form = make();
    focus_on(form, Field::DockBar);
    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::DockBar), "half");
    EXPECT_EQ(form.clean_values().dock_bar, "half");
    EXPECT_EQ(form.choice_label(Field::DockBar), "Half height");
    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::DockBar), "none");
    EXPECT_EQ(form.choice_label(Field::DockBar), "No bar");
}

TEST(SettingsFormStyleTest, a_wrong_bar_is_a_problem)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.dock_bar = "tall";
    EXPECT_FALSE(make(v).problem(Field::DockBar).empty());
    v.dock_bar = "half";
    EXPECT_TRUE(make(v).problem().empty());
}

TEST(SettingsFormStyleTest, the_click_on_the_focused_window_is_a_choice)
{
    EXPECT_TRUE(SettingsForm::is_choice(Field::DockClick));
    EXPECT_EQ(SettingsForm::section_of(Field::DockClick),
              SettingsForm::Section::PanelDock);
    EXPECT_NE(std::string(SettingsForm::hint(Field::DockClick)), "");
    SettingsForm form = make();
    EXPECT_EQ(form.choice_label(Field::DockClick), "Minimize");
    focus_on(form, Field::DockClick);
    form.key(Key::Right);
    EXPECT_EQ(form.text(Field::DockClick), "focus");
    EXPECT_EQ(form.clean_values().dock_click, "focus");
    EXPECT_EQ(form.choice_label(Field::DockClick), "Keep");
}

TEST(SettingsFormStyleTest, the_icon_of_the_desktop_is_a_switch)
{
    EXPECT_TRUE(SettingsForm::is_choice(Field::DockDesktop));
    EXPECT_EQ(SettingsForm::section_of(Field::DockDesktop),
              SettingsForm::Section::PanelDock);
    EXPECT_NE(std::string(SettingsForm::hint(Field::DockDesktop)), "");
    SettingsForm form = make();
    EXPECT_EQ(form.values().dock_desktop, "no"); // the default
    focus_on(form, Field::DockDesktop);
    form.key(Key::Right);
    EXPECT_EQ(form.clean_values().dock_desktop, "yes");
    EXPECT_EQ(form.choice_label(Field::DockDesktop), "Yes");
}

TEST(SettingsFormStyleTest, a_wrong_icon_of_the_desktop_is_a_problem)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.dock_desktop = "maybe";
    EXPECT_FALSE(make(v).problem(Field::DockDesktop).empty());
    v.dock_desktop = "yes";
    EXPECT_TRUE(make(v).problem().empty());
}

TEST(SettingsFormStyleTest, a_wrong_click_is_a_problem)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.dock_click = "close";
    EXPECT_FALSE(make(v).problem(Field::DockClick).empty());
    v.dock_click = "focus";
    EXPECT_TRUE(make(v).problem().empty());
}

TEST(SettingsFormStyleTest, the_hot_corner_is_a_choice_of_panel_and_dock)
{
    EXPECT_TRUE(SettingsForm::is_choice(Field::HotCorner));
    EXPECT_EQ(SettingsForm::section_of(Field::HotCorner),
              SettingsForm::Section::PanelDock);
    EXPECT_NE(std::string(SettingsForm::hint(Field::HotCorner)), "");
    SettingsForm form = make();
    EXPECT_EQ(form.choice_label(Field::HotCorner), "Nothing");

    focus_on(form, Field::HotCorner);
    form.key(Key::Right);

    EXPECT_EQ(form.clean_values().hot_corner, "show-desktop");
    EXPECT_EQ(form.choice_label(Field::HotCorner), "Show desktop");
}

TEST(SettingsFormStyleTest, a_wrong_hot_corner_is_a_problem)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.hot_corner = "lock";
    EXPECT_FALSE(make(v).problem(Field::HotCorner).empty());
    v.hot_corner = "show-desktop";
    EXPECT_TRUE(make(v).problem().empty());
}

TEST(SettingsFormStyleTest,
     the_picture_is_between_the_launcher_and_the_wallpaper)
{
    const SettingsForm form = make();
    const Rect thumb = form.thumbnail_rect();

    EXPECT_GT(thumb.y, form.field_rect(Field::LauncherStyle).y);
    EXPECT_LT(thumb.y + thumb.height, form.field_rect(Field::Wallpaper).y);
}

TEST(SettingsFormScaleTest, the_scale_is_in_the_displays_with_the_monitors)
{
    EXPECT_EQ(SettingsForm::section_of(Field::Scale),
              SettingsForm::Section::Displays);
}

namespace {

using Program = SettingsForm::Program;

//! A form with the programs of the autostart: a of the system, b of the user
//! (both on), c of the system turned off, d that can't start
SettingsForm make_programs()
{
    SettingsForm form = make();
    form.set_programs(
            {{"a.desktop", "Network", true, true, ""},
             {"b.desktop", "Clipboard", false, true, ""},
             {"c.desktop", "Updates", true, false, ""},
             {"d.desktop", "Reader", true, false, "has a condition"}});
    return form;
}

} // namespace

TEST(SettingsFormProgramsTest, the_field_opens_the_list_with_return_or_space)
{
    SettingsForm form = make_programs();
    focus_on(form, Field::SessionPrograms);

    EXPECT_TRUE(form.key(Key::Return));

    EXPECT_EQ(form.view(), View::Programs);
    EXPECT_EQ(form.result(), Result::Editing);

    form.close_programs(true);
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.focus(), Field::SessionPrograms);
    EXPECT_TRUE(form.type(" "));
    EXPECT_EQ(form.view(), View::Programs);
}

TEST(SettingsFormProgramsTest, a_click_on_the_button_opens_the_list)
{
    SettingsForm form = make_programs();
    form.set_section(SettingsForm::Section::Session);

    EXPECT_TRUE(click(form, form.button_rect(Field::SessionPrograms)));

    EXPECT_EQ(form.view(), View::Programs);
}

TEST(SettingsFormProgramsTest, the_field_has_no_text_to_type_or_edit)
{
    SettingsForm form = make_programs();
    focus_on(form, Field::SessionPrograms);

    EXPECT_FALSE(form.type("x"));
    EXPECT_FALSE(form.key(Key::Left));
    EXPECT_FALSE(form.key(Key::Back));
    EXPECT_TRUE(form.problem().empty());
}

TEST(SettingsFormProgramsTest, the_summary_counts_the_programs_that_start)
{
    EXPECT_EQ(make_programs().programs_summary(), "2 on, 2 off");
    EXPECT_EQ(make().programs_summary(), "None found");
}

TEST(SettingsFormProgramsTest, space_switches_the_selected_program)
{
    SettingsForm form = make_programs();
    form.open_programs();

    EXPECT_TRUE(form.type(" "));
    EXPECT_FALSE(form.programs()[0].enabled);
    form.key(Key::Down);
    form.key(Key::Down);
    EXPECT_TRUE(form.type(" "));
    EXPECT_TRUE(form.programs()[2].enabled);
    EXPECT_EQ(form.programs_summary(), "2 on, 2 off");
}

TEST(SettingsFormProgramsTest, a_program_that_can_not_start_is_not_switched)
{
    SettingsForm form = make_programs();
    form.open_programs();
    form.key(Key::End);

    EXPECT_EQ(form.selected(), 3u);
    EXPECT_FALSE(form.type(" "));
    EXPECT_FALSE(form.programs()[3].enabled);
}

TEST(SettingsFormProgramsTest, other_text_does_not_switch_anything)
{
    SettingsForm form = make_programs();
    form.open_programs();

    EXPECT_FALSE(form.type("x"));
    EXPECT_FALSE(form.key(Key::Left));
    EXPECT_TRUE(form.programs()[0].enabled);
}

TEST(SettingsFormProgramsTest, a_click_on_a_row_selects_it_and_switches_it)
{
    SettingsForm form = make_programs();
    form.open_programs();

    EXPECT_TRUE(click(form, form.row_rect(1)));

    EXPECT_EQ(form.selected(), 1u);
    EXPECT_FALSE(form.programs()[1].enabled);
    EXPECT_TRUE(click(form, form.row_rect(3))); // it can't start: selected only
    EXPECT_EQ(form.selected(), 3u);
    EXPECT_FALSE(form.programs()[3].enabled);
}

TEST(SettingsFormProgramsTest, the_space_under_the_last_row_is_no_row)
{
    SettingsForm form = make_programs();
    form.open_programs();
    const Rect after = form.row_rect(4);

    form.press(center_x(after), center_y(after));

    EXPECT_FALSE(form.release(center_x(after), center_y(after)));
}

TEST(SettingsFormProgramsTest, return_and_done_keep_the_switches)
{
    SettingsForm form = make_programs();
    form.open_programs();
    form.type(" ");
    form.key(Key::Return);

    EXPECT_EQ(form.view(), View::Form);
    EXPECT_FALSE(form.programs()[0].enabled);

    form.open_programs();
    form.type(" ");
    EXPECT_TRUE(click(form, form.save_rect()));
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_TRUE(form.programs()[0].enabled);
    EXPECT_EQ(form.result(), Result::Editing); // the form is not saved yet
}

TEST(SettingsFormProgramsTest, escape_and_cancel_bring_the_switches_back)
{
    SettingsForm form = make_programs();
    form.open_programs();
    form.type(" ");
    form.key(Key::Escape);

    EXPECT_EQ(form.view(), View::Form);
    EXPECT_TRUE(form.programs()[0].enabled);
    EXPECT_EQ(form.result(), Result::Editing);

    form.open_programs();
    form.type(" ");
    EXPECT_TRUE(click(form, form.cancel_rect()));
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_TRUE(form.programs()[0].enabled);
    EXPECT_EQ(form.result(), Result::Editing);
}

TEST(SettingsFormProgramsTest, a_long_list_scrolls_with_the_keys_and_the_wheel)
{
    SettingsForm form = make();
    form.resize(500, 300);
    std::vector<Program> many;
    many.reserve(30);
    for (int i = 0; i < 30; ++i) {
        many.push_back({"p" + std::to_string(i) + ".desktop",
                        "Program " + std::to_string(i), false, true, ""});
    }
    form.set_programs(many);
    form.open_programs();

    EXPECT_TRUE(form.key(Key::End));
    EXPECT_EQ(form.selected(), 29u);
    EXPECT_GT(form.first(), 0u);
    EXPECT_LE(form.selected(), form.first() + form.visible_rows() - 1);
    EXPECT_TRUE(form.key(Key::Home));
    EXPECT_EQ(form.first(), 0u);
    EXPECT_TRUE(form.wheel(2));
    EXPECT_GT(form.first(), 0u);
}

TEST(SettingsFormProgramsTest, the_list_does_not_take_the_form_values)
{
    SettingsForm form = make_programs();
    const SettingsForm::Values before = form.values();
    form.open_programs();
    form.type(" ");
    form.close_programs(true);

    EXPECT_EQ(form.values().font, before.font);
    EXPECT_EQ(form.values().session_autostart, before.session_autostart);
}

// The keyboard: the layouts, the key that switches them and the shortcuts

namespace {

//! A form with a few layouts, the Czech one and the US one chosen (in this
//! order); the list is sorted by the name as the system gives it
SettingsForm make_layouts()
{
    SettingsForm form = make();
    form.resize(500, 400);
    form.set_layouts({{"cz", "", "Czech"},
                      {"cz", "qwerty", "Czech (QWERTY)"},
                      {"de", "", "German"},
                      {"us", "", "English (US)"},
                      {"fr", "", "French"}},
                     {{"cz", "", "Czech"}, {"us", "", "English (US)"}});
    return form;
}

} // namespace

TEST(SettingsFormKeyboardTest, the_fields_are_in_the_section_keyboard)
{
    EXPECT_STREQ(SettingsForm::section_title(SettingsForm::Section::Keyboard),
                 "Keyboard");
    EXPECT_EQ(SettingsForm::section_fields(SettingsForm::Section::Keyboard),
              (std::vector<Field>{Field::KeyboardLayouts, Field::KeyboardSwitch,
                                  Field::KeyboardIndicator,
                                  Field::KeyboardShortcuts}));
}

TEST(SettingsFormKeyboardTest, the_switch_is_a_choice_of_the_keys)
{
    SettingsForm form = make();
    focus_on(form, Field::KeyboardSwitch);

    EXPECT_TRUE(SettingsForm::is_choice(Field::KeyboardSwitch));
    EXPECT_EQ(form.choice_label(Field::KeyboardSwitch), "None");
    EXPECT_TRUE(form.type(" "));
    EXPECT_EQ(form.values().keyboard_switch, "grp:caps_toggle");
    EXPECT_EQ(form.choice_label(Field::KeyboardSwitch), "Caps Lock");
    EXPECT_TRUE(form.key(Key::Back)); // back to none
    EXPECT_EQ(form.values().keyboard_switch, "");
    EXPECT_TRUE(form.problem().empty());
}

TEST(SettingsFormKeyboardTest, the_clean_values_have_the_switch)
{
    SettingsForm form = make();
    focus_on(form, Field::KeyboardSwitch);
    form.type(" ");

    EXPECT_EQ(form.clean_values().keyboard_switch, "grp:caps_toggle");
}

TEST(SettingsFormKeyboardTest, a_switch_of_the_file_that_is_not_offered_is_kept)
{
    SettingsForm::Values values = V("Gamma", "xterm -e", "1");
    values.keyboard_switch = "grp:shift_caps_toggle";
    SettingsForm form = make(values);
    focus_on(form, Field::KeyboardSwitch);

    EXPECT_TRUE(form.problem().empty());
    EXPECT_EQ(form.choice_label(Field::KeyboardSwitch),
              "grp:shift_caps_toggle");
    EXPECT_EQ(form.values().keyboard_switch, "grp:shift_caps_toggle");
}

TEST(SettingsFormKeyboardTest, a_wrong_switch_is_a_problem)
{
    SettingsForm::Values values = V("Gamma", "xterm -e", "1");
    values.keyboard_switch = "-print";
    SettingsForm form = make(values);
    focus_on(form, Field::KeyboardSwitch);

    EXPECT_FALSE(form.problem().empty());
}

TEST(SettingsFormKeyboardTest,
     the_fields_that_open_a_list_open_it_and_have_no_text)
{
    SettingsForm form = make_layouts();
    for (const Field f : {Field::KeyboardLayouts, Field::KeyboardShortcuts}) {
        focus_on(form, f);
        EXPECT_FALSE(form.type("x"));
        EXPECT_FALSE(form.key(Key::Left));
        EXPECT_FALSE(form.key(Key::Back));
        EXPECT_TRUE(form.problem().empty());
    }
    focus_on(form, Field::KeyboardLayouts);
    EXPECT_TRUE(form.key(Key::Return));
    EXPECT_EQ(form.view(), View::Layouts);
    form.close_layouts(true);
    EXPECT_EQ(form.focus(), Field::KeyboardLayouts);
    EXPECT_TRUE(form.type(" "));
    EXPECT_EQ(form.view(), View::Layouts);
    form.close_layouts(true);

    focus_on(form, Field::KeyboardShortcuts);
    EXPECT_TRUE(form.key(Key::Return));
    EXPECT_EQ(form.view(), View::Shortcuts);
    form.close_shortcuts();
    EXPECT_EQ(form.focus(), Field::KeyboardShortcuts);
    EXPECT_TRUE(form.type(" "));
    EXPECT_EQ(form.view(), View::Shortcuts);
}

TEST(SettingsFormKeyboardTest, the_summary_lists_the_chosen_layouts_in_order)
{
    EXPECT_EQ(make().layouts_summary(), "System default");
    EXPECT_EQ(make_layouts().layouts_summary(), "cz, us");
    SettingsForm form = make();
    form.set_layouts({{"us", "intl", "English (intl.)"}},
                     {{"us", "intl", "English (intl.)"}});
    EXPECT_EQ(form.layouts_summary(), "us(intl)");
}

TEST(SettingsFormKeyboardTest, a_chosen_layout_the_system_lacks_is_in_the_list)
{
    SettingsForm form = make();
    form.set_layouts({{"cz", "", "Czech"}}, {{"xx", "", "xx"}});

    ASSERT_EQ(form.layout_rows().size(), 2u);
    EXPECT_EQ(form.layouts().size(), 1u);
    EXPECT_EQ(form.layouts()[0].id, "xx");
}

TEST(SettingsFormKeyboardTest, space_chooses_and_drops_the_selected_layout)
{
    SettingsForm form = make_layouts();
    form.open_layouts();
    // the list opens at the first chosen layout, Czech
    EXPECT_EQ(form.selected(), 0u);

    EXPECT_TRUE(form.type(" ")); // drops it, English becomes the first
    EXPECT_EQ(form.layouts_summary(), "us");
    form.key(Key::Down);
    form.key(Key::Down); // German
    EXPECT_TRUE(form.type(" "));
    EXPECT_EQ(form.layouts_summary(), "us, de");
    EXPECT_EQ(form.layout_rows()[2].order, 2u);
}

TEST(SettingsFormKeyboardTest, only_four_layouts_can_be_chosen)
{
    SettingsForm form = make();
    form.resize(500, 400);
    form.set_layouts({{"a", "", "A"},
                      {"b", "", "B"},
                      {"c", "", "C"},
                      {"d", "", "D"},
                      {"e", "", "E"}},
                     {});
    form.open_layouts();
    for (int i = 0; i < 4; ++i) {
        EXPECT_TRUE(form.type(" "));
        form.key(Key::Down);
    }
    EXPECT_FALSE(form.type(" ")); // the fifth
    EXPECT_EQ(form.layouts().size(), 4u);
}

TEST(SettingsFormKeyboardTest, the_letters_go_to_the_first_name_that_begins_so)
{
    SettingsForm form = make_layouts();
    form.open_layouts();

    EXPECT_TRUE(form.type("g"));
    EXPECT_EQ(form.layouts_find(), "g");
    EXPECT_EQ(form.selected(), 2u); // German
    EXPECT_TRUE(form.type("x"));    // nothing begins with "gx": it is not typed
    EXPECT_EQ(form.layouts_find(), "g");
    EXPECT_TRUE(form.key(Key::Back));
    EXPECT_EQ(form.layouts_find(), "");
    EXPECT_TRUE(form.type("F"));
    EXPECT_EQ(form.selected(), 4u); // French, in any case
}

TEST(SettingsFormKeyboardTest, a_longer_search_stays_at_the_name_that_is_found)
{
    SettingsForm form = make_layouts();
    form.open_layouts();

    form.type("g");
    form.type("e"); // German is selected already
    form.type("r");
    EXPECT_EQ(form.layouts_find(), "ger");
    EXPECT_EQ(form.selected(), 2u);
}

TEST(SettingsFormKeyboardTest, space_chooses_the_found_layout)
{
    SettingsForm form = make_layouts();
    form.open_layouts();
    form.type("f"); // French
    EXPECT_EQ(form.selected(), 4u);

    EXPECT_TRUE(form.type(" "));
    EXPECT_EQ(form.layouts_summary(), "cz, us, fr");
    EXPECT_EQ(form.layouts_find(), "f"); // a space is not a part of a name
}

TEST(SettingsFormKeyboardTest,
     escape_clears_the_search_then_takes_the_choice_back)
{
    SettingsForm form = make_layouts();
    form.open_layouts();
    form.type(" "); // drops Czech
    form.type("e");

    EXPECT_TRUE(form.key(Key::Escape)); // the search
    EXPECT_EQ(form.view(), View::Layouts);
    EXPECT_EQ(form.layouts_find(), "");
    EXPECT_TRUE(form.key(Key::Escape));
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.layouts_summary(), "cz, us");
    EXPECT_EQ(form.focus(), Field::KeyboardLayouts);
    EXPECT_EQ(form.section(), SettingsForm::Section::Keyboard);
}

TEST(SettingsFormKeyboardTest, return_and_done_keep_the_choice)
{
    SettingsForm form = make_layouts();
    form.open_layouts();
    form.type(" ");
    EXPECT_TRUE(form.key(Key::Return));
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.layouts_summary(), "us");

    form.open_layouts();
    form.type(" ");
    const Rect done = form.save_rect();
    EXPECT_TRUE(click(form, done));
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_NE(form.layouts_summary(), "us");
}

TEST(SettingsFormKeyboardTest, cancel_takes_the_choice_back)
{
    SettingsForm form = make_layouts();
    form.open_layouts();
    form.type(" ");
    EXPECT_TRUE(click(form, form.cancel_rect()));
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.layouts_summary(), "cz, us");
}

TEST(SettingsFormKeyboardTest, a_click_on_a_row_chooses_the_layout)
{
    SettingsForm form = make_layouts();
    form.open_layouts();

    EXPECT_TRUE(click(form, form.row_rect(2))); // German
    EXPECT_EQ(form.selected(), 2u);
    EXPECT_EQ(form.layouts_summary(), "cz, us, de");
}

TEST(SettingsFormKeyboardTest, the_arrows_start_a_new_search)
{
    SettingsForm form = make_layouts();
    form.open_layouts();
    form.type("g");
    form.key(Key::Down);

    EXPECT_EQ(form.layouts_find(), "");
}

TEST(SettingsFormKeyboardTest, the_shortcuts_are_only_shown)
{
    SettingsForm form = make();
    form.resize(500, 400);
    form.open_shortcuts();

    EXPECT_FALSE(form.shortcut_rows().empty());
    EXPECT_FALSE(form.type(" "));
    EXPECT_FALSE(form.type("x"));
    EXPECT_TRUE(form.key(Key::Down));
    EXPECT_EQ(form.selected(), 1u);
    // a click on a row only selects it
    EXPECT_TRUE(click(form, form.row_rect(2)));
    EXPECT_EQ(form.selected(), 2u);
    EXPECT_EQ(form.view(), View::Shortcuts);
    EXPECT_TRUE(form.key(Key::Escape));
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.focus(), Field::KeyboardShortcuts);
}

TEST(SettingsFormKeyboardTest, the_indicator_in_the_panel_is_a_yes_or_no_choice)
{
    SettingsForm form = make();
    focus_on(form, Field::KeyboardIndicator);

    EXPECT_TRUE(SettingsForm::is_choice(Field::KeyboardIndicator));
    EXPECT_EQ(form.values().keyboard_indicator, "no"); // the default
    EXPECT_TRUE(form.type(" "));
    EXPECT_EQ(form.values().keyboard_indicator, "yes");
    EXPECT_EQ(form.clean_values().keyboard_indicator, "yes");
    EXPECT_EQ(form.choice_label(Field::KeyboardIndicator), "Yes");
    EXPECT_TRUE(form.problem().empty());
    EXPECT_EQ(SettingsForm::section_of(Field::KeyboardIndicator),
              SettingsForm::Section::Keyboard);
}

TEST(SettingsFormKeyboardTest, a_wrong_indicator_is_a_problem)
{
    SettingsForm::Values values = V("Gamma", "xterm -e", "1");
    values.keyboard_indicator = "maybe";
    SettingsForm form = make(values);
    focus_on(form, Field::KeyboardIndicator);

    EXPECT_FALSE(form.problem().empty());
}

// ---- The list of the plugins ----

namespace {

using tiny::plugin::SettingSpec;
using tiny::plugin::SettingType;

SettingSpec spec(const char* key, SettingType type, const char* fallback)
{
    SettingSpec s;
    s.key = key;
    s.label = key;
    s.type = type;
    s.fallback = fallback;
    return s;
}

//! Four plugins: a (system, with settings), b (user, no settings), c (system,
//! broken) and d (user, off)
SettingsForm make_plugins()
{
    SettingsForm form = make();
    SettingsForm::PluginRow a;
    a.id = "a";
    a.name = "Alpha";
    a.origin = "System";
    a.enabled = true;
    SettingSpec units = spec("units", SettingType::Choice, "metric");
    units.choices = {{"metric", "Celsius"}, {"imperial", "Fahrenheit"}};
    SettingSpec city = spec("city", SettingType::Text, "Brno");
    SettingSpec days = spec("days", SettingType::Number, "3");
    days.min = 1;
    days.max = 7;
    SettingSpec loud = spec("loud", SettingType::Toggle, "no");
    a.specs = {units, city, days, loud};
    a.values = {"metric", "Brno", "3", "no"};
    SettingsForm::PluginRow b;
    b.id = "b";
    b.name = "Beta";
    b.user = true;
    b.origin = "User";
    b.enabled = true;
    SettingsForm::PluginRow c;
    c.id = "c";
    c.name = "Gamma";
    c.origin = "System";
    c.reason = "plugin.lua is missing";
    SettingsForm::PluginRow d;
    d.id = "d";
    d.name = "Delta";
    d.user = true;
    d.origin = "User";
    form.set_plugins({a, b, c, d});
    return form;
}

} // namespace

TEST(SettingsFormPluginsTest, the_section_is_the_list_of_the_plugins)
{
    SettingsForm form = make_plugins();
    EXPECT_STREQ(SettingsForm::section_title(SettingsForm::Section::Plugins),
                 "Plugins");
    EXPECT_EQ(SettingsForm::section_fields(SettingsForm::Section::Plugins),
              (std::vector<Field>{Field::Plugins}));
    EXPECT_EQ(SettingsForm::section_of(Field::Plugins),
              SettingsForm::Section::Plugins);
    EXPECT_EQ(form.problem(Field::Plugins), "");

    EXPECT_TRUE(click(form, form.section_rect(SettingsForm::Section::Plugins)));
    EXPECT_EQ(form.view(), View::Plugins);
    EXPECT_EQ(form.section(), SettingsForm::Section::Plugins);
    EXPECT_TRUE(form.shows_sidebar());
    // the rows are right of the panel, from the top
    EXPECT_EQ(form.row_rect(0).x, form.sidebar_rect().width);
    EXPECT_EQ(form.row_rect(0).y, SettingsForm::Metrics().margin);
    EXPECT_EQ(form.row_rect(0).x + form.row_rect(0).width, 500);
}

TEST(SettingsFormPluginsTest, the_section_is_left_by_the_panel_and_the_keys)
{
    SettingsForm form = make_plugins();
    form.set_section(SettingsForm::Section::Plugins);
    EXPECT_TRUE(click(form, form.section_rect(SettingsForm::Section::Fonts)));
    EXPECT_EQ(form.view(), View::Form);

    form.set_section(SettingsForm::Section::Security);
    EXPECT_TRUE(form.key(Key::NextSection));
    EXPECT_EQ(form.view(), View::Plugins);
    EXPECT_TRUE(form.key(Key::NextSection));
    EXPECT_EQ(form.section(), SettingsForm::Section::Appearance);
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_TRUE(form.key(Key::PrevSection));
    EXPECT_EQ(form.view(), View::Plugins);
    EXPECT_TRUE(form.key(Key::PrevSection));
    EXPECT_EQ(form.section(), SettingsForm::Section::Security);
}

TEST(SettingsFormPluginsTest, left_and_up_from_the_first_row_go_to_the_panel)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    ASSERT_EQ(form.view(), View::Plugins);
    EXPECT_TRUE(form.key(Key::Left));
    EXPECT_TRUE(form.sidebar_focused());
    EXPECT_TRUE(form.key(Key::Up));
    EXPECT_EQ(form.section(), SettingsForm::Section::Security);
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_TRUE(form.key(Key::Down)); // the list of plugins again
    EXPECT_EQ(form.view(), View::Plugins);
    EXPECT_TRUE(form.key(Key::Return));
    EXPECT_FALSE(form.sidebar_focused());
    EXPECT_TRUE(form.key(Key::Up));
    EXPECT_TRUE(form.sidebar_focused());
}

TEST(SettingsFormPluginsTest, a_click_left_of_a_row_switches_nothing)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    const Rect row = form.row_rect(0);
    const int below = form.section_rect(SettingsForm::Section::Plugins).y +
                      form.section_rect(SettingsForm::Section::Plugins).height;
    EXPECT_FALSE(click(form, {2, below + 2, 1, 1}));
    EXPECT_TRUE(form.plugins()[0].enabled);
    EXPECT_TRUE(click(form, {row.x + 2, row.y + 2, 1, 1}));
    EXPECT_FALSE(form.plugins()[0].enabled);
}

TEST(SettingsFormPluginsTest, return_and_save_save_the_form)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    EXPECT_TRUE(form.key(Key::Return));
    EXPECT_EQ(form.result(), Result::Saved);

    SettingsForm other = make_plugins();
    other.open_plugins();
    EXPECT_TRUE(click(other, other.save_rect()));
    EXPECT_EQ(other.result(), Result::Saved);
}

TEST(SettingsFormPluginsTest, escape_and_cancel_close_the_form)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    EXPECT_TRUE(form.key(Key::Escape));
    EXPECT_EQ(form.result(), Result::Cancelled);

    SettingsForm other = make_plugins();
    other.open_plugins();
    EXPECT_TRUE(click(other, other.cancel_rect()));
    EXPECT_EQ(other.result(), Result::Cancelled);
}

TEST(SettingsFormPluginsTest, the_section_is_not_closed_like_a_page)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    form.close_plugins(true);
    EXPECT_EQ(form.view(), View::Plugins);
}

TEST(SettingsFormPluginsTest, save_goes_to_a_wrong_field_of_another_section)
{
    SettingsForm form = make_plugins();
    focus_on(form, Field::Terminal);
    while (form.key(Key::Back)) {}
    form.open_plugins();
    EXPECT_TRUE(click(form, form.save_rect()));
    EXPECT_EQ(form.result(), Result::Editing);
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.focus(), Field::Terminal);
}

TEST(SettingsFormPluginsTest, a_change_takes_the_message_of_a_failed_write_away)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    form.reject("Not saved");
    form.type(" ");
    EXPECT_EQ(form.status(), "");
    form.reject("Not saved");
    form.key(Key::Down);
    form.key(Key::Delete);
    EXPECT_EQ(form.status(), "");
}

TEST(SettingsFormPluginsTest,
     a_build_without_plugins_has_a_field_that_says_so_and_opens_the_list)
{
    SettingsForm form = make_plugins();
    form.set_plugins_supported(false);
    form.set_section(SettingsForm::Section::Plugins);
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.summary(Field::Plugins), "Not supported");
    EXPECT_NE(*SettingsForm::hint(Field::Plugins), '\0');
    EXPECT_NE(*SettingsForm::note(Field::Plugins), '\0');

    EXPECT_TRUE(form.key(Key::Return));
    EXPECT_EQ(form.view(), View::Plugins);
    EXPECT_FALSE(form.shows_sidebar());
    EXPECT_EQ(form.row_rect(0).x, 0);
    EXPECT_FALSE(form.key(Key::NextSection));
    form.close_plugins(true);
    EXPECT_EQ(form.view(), View::Form);

    EXPECT_TRUE(click(form, form.button_rect(Field::Plugins)));
    EXPECT_EQ(form.view(), View::Plugins);
}

TEST(SettingsFormPluginsTest, space_and_a_click_switch_a_plugin)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    EXPECT_TRUE(form.type(" "));
    EXPECT_FALSE(form.plugins()[0].enabled);
    EXPECT_TRUE(form.type(" "));
    EXPECT_TRUE(form.plugins()[0].enabled);
    click(form, form.row_rect(3)); // d: a click selects and switches
    EXPECT_EQ(form.selected(), 3u);
    EXPECT_TRUE(form.plugins()[3].enabled);
}

TEST(SettingsFormPluginsTest, a_plugin_with_a_problem_can_not_be_switched_on)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    form.key(Key::End);
    form.key(Key::Up); // c
    EXPECT_EQ(form.selected(), 2u);
    EXPECT_FALSE(form.type(" "));
    EXPECT_FALSE(form.plugins()[2].enabled);
}

TEST(SettingsFormPluginsTest, delete_marks_a_plugin_of_the_user_for_removal)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    EXPECT_FALSE(form.key(Key::Delete)); // a is of the system
    EXPECT_FALSE(form.plugins()[0].remove);
    form.key(Key::Down); // b
    EXPECT_TRUE(form.key(Key::Delete));
    EXPECT_TRUE(form.plugins()[1].remove);
    EXPECT_FALSE(form.type(" ")) << "a plugin that goes is not switched";
    EXPECT_TRUE(form.key(Key::Back)); // the mark is taken back
    EXPECT_FALSE(form.plugins()[1].remove);
}

TEST(SettingsFormPluginsTest, escape_and_cancel_bring_the_switches_back)
{
    SettingsForm form = make_plugins();
    form.set_plugins_supported(false);
    form.open_plugins();
    form.type(" ");
    form.key(Key::Down);
    form.key(Key::Delete);
    form.key(Key::Escape);
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.section(), SettingsForm::Section::Plugins);
    EXPECT_EQ(form.focus(), Field::Plugins);
    EXPECT_TRUE(form.plugins()[0].enabled);
    EXPECT_FALSE(form.plugins()[1].remove);

    form.open_plugins();
    form.type(" ");
    click(form, form.cancel_rect());
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_TRUE(form.plugins()[0].enabled);
}

TEST(SettingsFormPluginsTest, done_keeps_the_switches)
{
    SettingsForm form = make_plugins();
    form.set_plugins_supported(false);
    form.open_plugins();
    form.type(" ");
    EXPECT_TRUE(form.key(Key::Return)); // Return is Done
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_FALSE(form.plugins()[0].enabled);

    form.open_plugins();
    form.type(" ");
    click(form, form.save_rect());
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_TRUE(form.plugins()[0].enabled);
}

TEST(SettingsFormPluginsTest,
     right_opens_the_settings_of_a_plugin_that_has_them)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.view(), View::PluginSettings);
    EXPECT_EQ(form.page().id, "a");
    EXPECT_EQ(form.selected(), 0u);
}

TEST(SettingsFormPluginsTest, the_button_of_a_row_opens_the_settings)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    const Rect row = form.row_rect(0);
    const Rect button = form.plugin_button_rect(0);
    EXPECT_GE(button.y, row.y);
    EXPECT_LE(button.y + button.height, row.y + row.height);
    EXPECT_LT(button.x + button.width, row.x + row.width);
    // left of the button the click switches the plugin
    EXPECT_TRUE(click(form, {button.x - 4, button.y, 2, button.height}));
    EXPECT_EQ(form.view(), View::Plugins);
    EXPECT_FALSE(form.plugins()[0].enabled);
    EXPECT_TRUE(click(form, button));
    EXPECT_EQ(form.view(), View::PluginSettings);
    EXPECT_FALSE(form.plugins()[0].enabled);
    EXPECT_TRUE(form.key(Key::Escape));
    // a plugin without settings has no button: it is only switched
    click(form, form.plugin_button_rect(1));
    EXPECT_EQ(form.view(), View::Plugins);
    EXPECT_FALSE(form.plugins()[1].enabled);
}

TEST(SettingsFormPluginsTest, a_choice_goes_through_its_values)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    form.key(Key::Right);
    EXPECT_FALSE(form.page_typed());
    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.plugins()[0].values[0], "imperial");
    EXPECT_TRUE(form.key(Key::Right)); // round
    EXPECT_EQ(form.plugins()[0].values[0], "metric");
    EXPECT_TRUE(form.key(Key::Left));
    EXPECT_EQ(form.plugins()[0].values[0], "imperial");
    EXPECT_TRUE(form.type(" "));
    EXPECT_EQ(form.plugins()[0].values[0], "metric");
    click(form, form.row_rect(0));
    EXPECT_EQ(form.plugins()[0].values[0], "imperial");
}

TEST(SettingsFormPluginsTest, a_toggle_switches_with_space_and_arrows)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    form.key(Key::Right);
    form.key(Key::End);
    EXPECT_EQ(form.selected(), 3u);
    EXPECT_TRUE(form.type(" "));
    EXPECT_EQ(form.plugins()[0].values[3], "yes");
    EXPECT_TRUE(form.key(Key::Left));
    EXPECT_EQ(form.plugins()[0].values[3], "no");
}

TEST(SettingsFormPluginsTest, a_text_is_typed_with_a_cursor)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    form.key(Key::Right);
    form.key(Key::Down);
    EXPECT_TRUE(form.page_typed());
    EXPECT_EQ(form.page_edit().text(), "Brno");
    EXPECT_EQ(form.page_edit().cursor(), 4u);
    EXPECT_TRUE(form.type("!"));
    EXPECT_EQ(form.plugins()[0].values[1], "Brno!");
    EXPECT_TRUE(form.key(Key::Back));
    EXPECT_TRUE(form.key(Key::Home));
    EXPECT_TRUE(form.type("Ol "));
    EXPECT_EQ(form.plugins()[0].values[1], "Ol Brno");
    EXPECT_TRUE(form.key(Key::End));
    EXPECT_TRUE(form.key(Key::Left));
    EXPECT_TRUE(form.key(Key::Delete));
    EXPECT_EQ(form.plugins()[0].values[1], "Ol Brn");
    EXPECT_FALSE(form.type("\n")); // a control character is not typed
    // the text stays when the selection leaves it, and comes back
    form.key(Key::Down);
    form.key(Key::Up);
    EXPECT_EQ(form.page_edit().text(), "Ol Brn");
}

TEST(SettingsFormPluginsTest,
     a_number_out_of_its_range_is_a_problem_that_keeps_the_list)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    form.key(Key::Right);
    form.key(Key::Down);
    form.key(Key::Down);
    EXPECT_TRUE(form.page_typed());
    form.type("0"); // 30
    EXPECT_NE(form.page_problem().find("days"), std::string::npos);
    form.key(Key::Return);
    EXPECT_EQ(form.view(), View::PluginSettings) << "it can't be kept";
    EXPECT_NE(form.status().find("Not kept"), std::string::npos);
    form.key(Key::Back);
    EXPECT_EQ(form.page_edit().text(), "3");
    EXPECT_EQ(form.page_problem(), "");
    EXPECT_EQ(form.status(), "");
    EXPECT_TRUE(form.key(Key::Return));
    EXPECT_EQ(form.view(), View::Plugins);
    EXPECT_EQ(form.selected(), 0u) << "the plugin is selected again";
}

TEST(SettingsFormPluginsTest, escape_in_the_settings_brings_the_values_back)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    form.key(Key::Right);
    form.key(Key::Right);
    form.key(Key::Down);
    form.type("x");
    EXPECT_TRUE(form.key(Key::Escape));
    EXPECT_EQ(form.view(), View::Plugins);
    EXPECT_EQ(form.plugins()[0].values,
              (std::vector<std::string>{"metric", "Brno", "3", "no"}));
}

TEST(SettingsFormPluginsTest, tab_goes_round_the_settings_and_the_wheel_scrolls)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    form.key(Key::Right);
    EXPECT_TRUE(form.key(Key::Tab));
    EXPECT_EQ(form.selected(), 1u);
    EXPECT_TRUE(form.key(Key::BackTab));
    EXPECT_TRUE(form.key(Key::BackTab));
    EXPECT_EQ(form.selected(), 3u);
    EXPECT_TRUE(form.key(Key::Tab));
    EXPECT_EQ(form.selected(), 0u);
    EXPECT_TRUE(form.key(Key::PageDown));
    EXPECT_EQ(form.selected(), 3u);
    EXPECT_TRUE(form.key(Key::Home)); // a row that is chosen: the first row
    EXPECT_EQ(form.selected(), 0u);
    EXPECT_FALSE(form.key(Key::NextSection));
    EXPECT_FALSE(form.wheel(1)) << "all the rows fit";
}

TEST(SettingsFormPluginsTest,
     the_cancel_button_of_the_settings_goes_back_to_the_list)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    form.key(Key::Right);
    form.key(Key::Right);
    click(form, form.cancel_rect());
    EXPECT_EQ(form.view(), View::Plugins);
    EXPECT_EQ(form.plugins()[0].values[0], "metric");
    form.key(Key::Right);
    click(form, form.save_rect()); // Done
    EXPECT_EQ(form.view(), View::Plugins);
}

TEST(SettingsFormPluginsTest, a_plugin_without_settings_does_not_open_them)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    form.key(Key::Down); // b has none
    EXPECT_FALSE(form.key(Key::Right));
    EXPECT_EQ(form.view(), View::Plugins);
}

TEST(SettingsFormTest, a_low_window_scrolls_the_form_with_the_wheel)
{
    SettingsForm form = make();
    form.set_section(SettingsForm::Section::Appearance);
    form.resize(500, form.min_height());
    const int top = form.field_rect(Field::Theme).y;
    EXPECT_GT(form.form_thumb().height, 0);

    EXPECT_TRUE(form.wheel(1));
    EXPECT_LT(form.field_rect(Field::Theme).y, top);

    while (form.wheel(1)) {}
    // the last field is over the message and the buttons
    const Rect last = form.field_rect(Field::CursorSize);
    EXPECT_LE(last.y + last.height, form.footer_rect().y);

    while (form.wheel(-1)) {}
    EXPECT_EQ(form.field_rect(Field::Theme).y, top);
    EXPECT_FALSE(form.wheel(-1));
}

TEST(SettingsFormTest, a_window_that_shows_everything_does_not_scroll)
{
    SettingsForm form = make();
    form.set_section(SettingsForm::Section::Appearance);
    form.resize(500, form.form_height());
    EXPECT_EQ(form.form_thumb().height, 0);
    EXPECT_FALSE(form.wheel(1));
}

TEST(SettingsFormTest, tab_scrolls_to_the_field_that_has_the_focus)
{
    SettingsForm form = make();
    form.set_section(SettingsForm::Section::Appearance);
    form.resize(500, form.min_height());
    focus_on(form, Field::CursorSize);
    const Rect r = form.field_rect(Field::CursorSize);
    EXPECT_GE(r.y, 0);
    EXPECT_LE(r.y + r.height, form.footer_rect().y);
    form.key(Key::BackTab);
    form.key(Key::BackTab);
    EXPECT_GE(form.field_rect(form.focus()).y, 0);
}

TEST(SettingsFormTest, a_field_under_the_buttons_cannot_be_pressed)
{
    SettingsForm form = make();
    form.set_section(SettingsForm::Section::Appearance);
    form.resize(500, form.min_height());
    const Rect r = form.field_rect(Field::CursorSize);
    ASSERT_GT(r.y + r.height, form.footer_rect().y);
    form.press(center_x(r), form.footer_rect().y + 1);
    EXPECT_FALSE(form.release(center_x(r), form.footer_rect().y + 1));
}

TEST(SettingsFormTest, the_smallest_window_is_lower_than_the_form)
{
    const SettingsForm form = make();
    EXPECT_LE(form.min_height(), form.form_height());
    EXPECT_GE(form.min_height(), SettingsForm::Metrics().row_height);
}

TEST(SettingsFormSectionTest, a_low_window_scrolls_the_panel_with_the_wheel)
{
    SettingsForm form = make();
    using Section = SettingsForm::Section;
    form.resize(500, form.min_height());
    ASSERT_GT(form.max_sidebar_scroll(), 0);
    // the last section is under the window until the panel is scrolled
    const Rect last = form.section_rect(Section::Plugins);
    EXPECT_GT(last.y + last.height, form.sidebar_rect().height);

    EXPECT_EQ(form.sidebar_thumb().y, 0);
    EXPECT_GT(form.sidebar_thumb().height, 0);
    EXPECT_TRUE(form.wheel(1, 2));
    EXPECT_GT(form.sidebar_scroll(), 0);
    EXPECT_GT(form.sidebar_thumb().y, 0);
    while (form.wheel(1, 2)) {}
    const Rect scrolled = form.section_rect(Section::Plugins);
    EXPECT_LE(scrolled.y + scrolled.height, form.sidebar_rect().height);
    while (form.wheel(-1, 2)) {}
    EXPECT_EQ(form.sidebar_scroll(), 0);
    EXPECT_FALSE(form.wheel(-1, 2));
}

TEST(SettingsFormSectionTest, a_panel_that_fits_has_no_scroll_bar)
{
    SettingsForm form = make();
    form.resize(500, 2000);
    EXPECT_EQ(form.max_sidebar_scroll(), 0);
    EXPECT_EQ(form.sidebar_thumb().height, 0);
    EXPECT_FALSE(form.wheel(1, 2));
}

TEST(SettingsFormSectionTest, the_wheel_beside_the_panel_scrolls_the_form)
{
    SettingsForm form = make();
    form.set_section(SettingsForm::Section::Appearance);
    form.resize(500, form.min_height());
    ASSERT_GT(form.max_sidebar_scroll(), 0);
    EXPECT_TRUE(form.wheel(1, form.sidebar_rect().width + 5));
    EXPECT_EQ(form.sidebar_scroll(), 0);
}

TEST(SettingsFormSectionTest, a_section_in_a_scrolled_panel_can_be_clicked)
{
    SettingsForm form = make();
    using Section = SettingsForm::Section;
    form.resize(500, form.min_height());
    while (form.wheel(1, 2)) {}
    EXPECT_TRUE(click(form, form.section_rect(Section::Plugins)));
    EXPECT_EQ(form.section(), Section::Plugins);
}

TEST(SettingsFormSectionTest, the_panel_follows_the_section_in_a_low_window)
{
    SettingsForm form = make();
    using Section = SettingsForm::Section;
    form.resize(500, form.min_height());
    form.set_section(Section::Plugins);
    const Rect r = form.section_rect(Section::Plugins);
    EXPECT_GE(r.y, 0);
    EXPECT_LE(r.y + r.height, form.sidebar_rect().height);
    form.set_section(Section::Appearance);
    EXPECT_EQ(form.sidebar_scroll(), 0);
}

TEST(SettingsFormSectionTest, shift_tab_at_the_first_field_goes_to_the_panel)
{
    SettingsForm form = make();
    using Section = SettingsForm::Section;
    form.set_section(Section::Appearance);
    ASSERT_EQ(form.focus(),
              SettingsForm::section_fields(Section::Appearance).front());
    EXPECT_FALSE(form.sidebar_focused());
    EXPECT_TRUE(form.key(Key::BackTab));
    EXPECT_TRUE(form.sidebar_focused());
    // Down and Up change the section, the panel keeps the keyboard
    EXPECT_TRUE(form.key(Key::Down));
    EXPECT_EQ(form.section(), Section::Fonts);
    EXPECT_TRUE(form.sidebar_focused());
    EXPECT_TRUE(form.key(Key::Up));
    EXPECT_EQ(form.section(), Section::Appearance);
    EXPECT_TRUE(form.key(Key::Up)); // round to the last one
    EXPECT_EQ(form.section(), Section::Plugins);
    EXPECT_TRUE(form.sidebar_focused());
}

TEST(SettingsFormSectionTest, tab_at_the_last_field_goes_to_the_panel_and_back)
{
    SettingsForm form = make();
    using Section = SettingsForm::Section;
    form.set_section(Section::Security);
    focus_on(form, SettingsForm::section_fields(Section::Security).back());
    EXPECT_TRUE(form.key(Key::Tab));
    EXPECT_TRUE(form.sidebar_focused());
    EXPECT_TRUE(form.key(Key::Tab));
    EXPECT_FALSE(form.sidebar_focused());
    EXPECT_EQ(form.focus(),
              SettingsForm::section_fields(Section::Security).front());
}

TEST(SettingsFormSectionTest, on_the_panel_return_and_right_go_to_the_fields)
{
    for (const Key leave : {Key::Return, Key::Right, Key::Tab}) {
        SettingsForm form = make();
        form.set_section(SettingsForm::Section::Appearance);
        form.key(Key::BackTab);
        ASSERT_TRUE(form.sidebar_focused());
        EXPECT_TRUE(form.key(leave));
        EXPECT_FALSE(form.sidebar_focused());
        EXPECT_EQ(form.result(), SettingsForm::Result::Editing);
    }
}

TEST(SettingsFormSectionTest, on_the_panel_shift_tab_goes_to_the_last_field)
{
    SettingsForm form = make();
    using Section = SettingsForm::Section;
    form.set_section(Section::Appearance);
    form.key(Key::BackTab);
    EXPECT_TRUE(form.key(Key::BackTab));
    EXPECT_FALSE(form.sidebar_focused());
    EXPECT_EQ(form.focus(),
              SettingsForm::section_fields(Section::Appearance).back());
}

TEST(SettingsFormSectionTest, on_the_panel_home_end_and_escape)
{
    SettingsForm form = make();
    using Section = SettingsForm::Section;
    form.set_section(Section::Appearance);
    form.key(Key::BackTab);
    EXPECT_TRUE(form.key(Key::End));
    EXPECT_EQ(form.section(), Section::Plugins);
    EXPECT_TRUE(form.key(Key::Home));
    EXPECT_EQ(form.section(), Section::Appearance);
    EXPECT_FALSE(form.key(Key::Home));
    EXPECT_TRUE(form.key(Key::Escape));
    EXPECT_EQ(form.result(), SettingsForm::Result::Cancelled);
}

TEST(SettingsFormSectionTest, typing_on_the_panel_changes_no_field)
{
    SettingsForm form = make();
    form.set_section(SettingsForm::Section::Fonts);
    const std::string before = form.text(form.focus());
    form.key(Key::BackTab);
    ASSERT_TRUE(form.sidebar_focused());
    EXPECT_FALSE(form.type("x"));
    EXPECT_EQ(form.text(form.focus()), before);
}

TEST(SettingsFormSectionTest, a_click_takes_the_keyboard_from_the_panel)
{
    SettingsForm form = make();
    form.set_section(SettingsForm::Section::Appearance);
    form.key(Key::BackTab);
    ASSERT_TRUE(form.sidebar_focused());
    click(form, form.field_rect(Field::ClockFormat));
    EXPECT_FALSE(form.sidebar_focused());
}

// The switches of the panel, of the lock and of the programs

TEST(SettingsFormSwitchTest, every_switch_is_in_its_section)
{
    using Section = SettingsForm::Section;
    EXPECT_EQ(SettingsForm::section_fields(Section::PanelDock),
              (std::vector<Field>{Field::Dock, Field::DockClick,
                                  Field::DockDesktop, Field::ClockFormat,
                                  Field::ClockPosition, Field::WeekStart,
                                  Field::Notifications, Field::ApplicationsMenu,
                                  Field::SystemTray, Field::HotCorner}));
    EXPECT_EQ(SettingsForm::section_of(Field::LockBeforeSleep),
              Section::Security);
    EXPECT_EQ(SettingsForm::section_of(Field::Xsettings),
              Section::Applications);
}

TEST(SettingsFormSwitchTest, a_switch_is_yes_by_default_and_goes_to_no)
{
    for (const Field f : {Field::SystemTray, Field::ApplicationsMenu,
                          Field::LockBeforeSleep, Field::Xsettings}) {
        SettingsForm form = make();
        EXPECT_TRUE(SettingsForm::is_choice(f));
        EXPECT_EQ(form.choice_label(f), "Yes");
        focus_on(form, f);
        EXPECT_TRUE(form.key(Key::Right));
        EXPECT_EQ(form.text(f), "no");
        EXPECT_EQ(form.choice_label(f), "No");
        EXPECT_TRUE(form.type(" "));
        EXPECT_EQ(form.text(f), "yes");
    }
}

TEST(SettingsFormSwitchTest, the_switches_are_in_the_values_of_the_form)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.system_tray = "no";
    v.applications_menu = "no";
    v.lock_before_sleep = "no";
    v.xsettings = "no";
    const SettingsForm form = make(v);

    EXPECT_EQ(form.values().system_tray, "no");
    EXPECT_EQ(form.values().applications_menu, "no");
    EXPECT_EQ(form.clean_values().applications_menu, "no");
    EXPECT_EQ(form.clean_values().lock_before_sleep, "no");
    EXPECT_EQ(form.clean_values().xsettings, "no");
}

TEST(SettingsFormSwitchTest, a_switch_that_is_not_yes_or_no_is_a_problem)
{
    for (const Field f : {Field::SystemTray, Field::ApplicationsMenu,
                          Field::LockBeforeSleep, Field::Xsettings}) {
        SettingsForm::Values v = V("Gamma", "xterm -e", "1");
        v.system_tray = v.applications_menu = v.lock_before_sleep =
                v.xsettings = "maybe";
        EXPECT_FALSE(make(v).problem(f).empty());
    }
}

TEST(SettingsFormSwitchTest, the_switches_say_what_they_do)
{
    EXPECT_STRNE(SettingsForm::hint(Field::SystemTray), "");
    EXPECT_STRNE(SettingsForm::hint(Field::ApplicationsMenu), "");
    EXPECT_STRNE(SettingsForm::hint(Field::Xsettings), "");
    EXPECT_STRNE(SettingsForm::note(Field::LockBeforeSleep), "");
}

// The page of the commands of the main menu

namespace {

//! A form at the page of the commands, as the field of Power opens it
SettingsForm commands_form(const SettingsForm::Values& v = V("Gamma",
                                                             "xterm -e", "1"))
{
    SettingsForm form = make(v);
    form.resize(560, 600);
    focus_on(form, Field::Commands);
    form.key(Key::Return);
    return form;
}

//! Go down to the row with the key
void go_to(SettingsForm& form, const std::string& key)
{
    form.key(Key::Home);
    // Home moves the cursor in a typed row, so go up row by row
    for (size_t i = 0; i < form.page().specs.size(); ++i) {
        form.key(Key::Up);
    }
    for (size_t i = 0; i < form.page().specs.size(); ++i) {
        if (form.page().specs[form.selected()].key == key) {
            return;
        }
        form.key(Key::Down);
    }
    FAIL() << "no row " << key;
}

} // namespace

TEST(SettingsFormCommandsTest, the_field_of_power_opens_the_page)
{
    SettingsForm form = commands_form();

    EXPECT_EQ(SettingsForm::section_of(Field::Commands),
              SettingsForm::Section::Power);
    EXPECT_EQ(form.view(), View::Commands);
    Strings keys;
    for (const auto& spec : form.page().specs) {
        keys.push_back(spec.key);
    }
    EXPECT_EQ(keys, (Strings{"lock", "reboot", "poweroff", "suspend_item",
                             "suspend", "hibernate_item", "hibernate"}));
    EXPECT_STRNE(SettingsForm::hint(Field::Commands), "");
    EXPECT_STRNE(SettingsForm::note(Field::Commands), "");
    EXPECT_TRUE(form.page_typed());
}

TEST(SettingsFormCommandsTest, a_click_and_space_open_it_too)
{
    SettingsForm form = make();
    form.resize(560, form.form_height());
    form.set_section(SettingsForm::Section::Power);
    EXPECT_TRUE(click(form, form.button_rect(Field::Commands)));
    EXPECT_EQ(form.view(), View::Commands);

    form.key(Key::Escape);
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.focus(), Field::Commands);
    EXPECT_FALSE(form.type("x"));
    EXPECT_TRUE(form.type(" "));
    EXPECT_EQ(form.view(), View::Commands);
}

TEST(SettingsFormCommandsTest, an_empty_row_says_what_it_stands_for)
{
    SettingsForm form = commands_form();

    EXPECT_EQ(form.placeholder(0), "tiny-lock");
    EXPECT_EQ(form.placeholder(1), "Automatic");
    EXPECT_EQ(form.placeholder(3), "") << "a choice shows its value";
    EXPECT_EQ(form.placeholder(100), "");
    form.type("xlock");
    EXPECT_EQ(form.placeholder(0), "");
    form.key(Key::Escape);
    EXPECT_EQ(form.placeholder(1), "") << "not the page of the commands";
}

TEST(SettingsFormCommandsTest, done_keeps_what_was_typed)
{
    SettingsForm form = commands_form();
    go_to(form, "reboot");
    form.type("doas reboot");

    EXPECT_TRUE(click(form, form.save_rect()));

    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.section(), SettingsForm::Section::Power);
    EXPECT_EQ(form.result(), Result::Editing);
    EXPECT_EQ(form.values().reboot_command, "doas reboot");
    EXPECT_EQ(form.commands_summary(), "1 set");
}

TEST(SettingsFormCommandsTest, cancel_and_escape_bring_the_values_back)
{
    for (const bool escape : {true, false}) {
        SettingsForm form = commands_form();
        form.type("xlock");
        if (escape) {
            form.key(Key::Escape);
        } else {
            EXPECT_TRUE(click(form, form.cancel_rect()));
        }
        EXPECT_EQ(form.view(), View::Form);
        EXPECT_EQ(form.result(), Result::Editing);
        EXPECT_EQ(form.values().lock_command, "");
        EXPECT_EQ(form.commands_summary(), "Automatic");
    }
}

TEST(SettingsFormCommandsTest, an_item_goes_to_hidden_and_back)
{
    SettingsForm form = commands_form();
    go_to(form, "suspend_item");
    EXPECT_FALSE(form.page_typed());

    EXPECT_TRUE(form.type(" "));
    EXPECT_EQ(form.page().values[form.selected()], "off");
    EXPECT_TRUE(form.key(Key::Left));
    EXPECT_EQ(form.page().values[form.selected()], "");
    EXPECT_TRUE(click(form, form.row_rect(form.selected())));
    EXPECT_EQ(form.values().suspend_item, "off");
    form.key(Key::Return);
    EXPECT_EQ(form.values().suspend_item, "off");
    EXPECT_EQ(form.commands_summary(), "1 set");
}

TEST(SettingsFormCommandsTest, the_values_come_from_the_start)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.lock_command = "slock";
    v.hibernate_item = "off";
    v.poweroff_command = "  doas poweroff ";
    const SettingsForm form = make(v);

    EXPECT_EQ(form.values().lock_command, "slock");
    EXPECT_EQ(form.values().hibernate_item, "off");
    EXPECT_EQ(form.clean_values().poweroff_command, "doas poweroff");
    EXPECT_EQ(form.commands_summary(), "3 set");
}

TEST(SettingsFormCommandsTest, ctrl_page_down_does_not_leave_the_page)
{
    SettingsForm form = commands_form();

    EXPECT_FALSE(form.key(Key::NextSection));
    EXPECT_EQ(form.view(), View::Commands);
}

TEST(SettingsFormCommandsTest, close_commands_does_nothing_elsewhere)
{
    SettingsForm form = make();
    form.close_commands(false);
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_EQ(form.section(), SettingsForm::Section::Fonts);
}

TEST(SettingsFormSwitchTest, delete_and_backspace_bring_a_switch_to_its_default)
{
    const std::pair<Field, const char*> switches[] = {
            {Field::DisplayDpms, "yes"},      {Field::SessionAutostart, "yes"},
            {Field::SystemTray, "yes"},       {Field::LockBeforeSleep, "yes"},
            {Field::Xsettings, "yes"},        {Field::SessionConfirm, "no"},
            {Field::KeyboardIndicator, "no"}, {Field::ApplicationsMenu, "yes"},
            {Field::DockDesktop, "no"}};
    for (const auto& [f, value] : switches) {
        for (const Key pressed : {Key::Delete, Key::Back}) {
            SettingsForm form = make();
            focus_on(form, f);
            EXPECT_FALSE(form.key(pressed)) << "it is the default already";
            form.key(Key::Right);
            EXPECT_TRUE(form.key(pressed));
            EXPECT_EQ(form.text(f), value);
            EXPECT_EQ(form.problem(f), "");
        }
    }
}

TEST(SettingsFormCommandsTest, a_typed_command_takes_a_hidden_item_back)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.suspend_item = "off";
    v.hibernate_item = "off";
    SettingsForm form = commands_form(v);
    go_to(form, "suspend");
    EXPECT_EQ(form.commands_summary(), "2 set");

    form.type("zzz");

    EXPECT_EQ(form.values().suspend_item, "");
    EXPECT_EQ(form.values().suspend_command, "zzz");
    EXPECT_EQ(form.values().hibernate_item, "off");
    EXPECT_EQ(form.commands_summary(), "2 set") << "one for each item";
}

TEST(SettingsFormCommandsTest, a_command_that_is_cleared_leaves_the_item)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.suspend_command = "z";
    SettingsForm form = commands_form(v);
    go_to(form, "suspend_item");
    form.type(" ");
    go_to(form, "suspend");

    form.key(Key::Back);

    EXPECT_EQ(form.values().suspend_command, "");
    EXPECT_EQ(form.values().suspend_item, "off");
}

TEST(SettingsFormCommandsTest, the_rows_say_what_the_system_files_have)
{
    SettingsForm form = make();
    SettingsForm::Values system;
    system.reboot_command = "sudo reboot";
    system.suspend_item = "off";
    form.set_system_commands(system);
    focus_on(form, Field::Commands);
    form.key(Key::Return);

    EXPECT_EQ(form.placeholder(0), "tiny-lock");
    EXPECT_EQ(form.placeholder(1), "sudo reboot (system file)");
    EXPECT_EQ(form.placeholder(4), "Hidden (system file)");
    EXPECT_EQ(form.page().specs[3].choices.front().label,
              "System file: hidden");
    EXPECT_EQ(form.page().specs[5].choices.front().label, "Automatic");
}

TEST(SettingsFormCommandsTest, a_command_with_a_tab_does_not_block_the_page)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.lock_command = "slock\t-x";
    SettingsForm form = commands_form(v);

    EXPECT_TRUE(form.page_value_valid(0));
    EXPECT_EQ(form.page_problem(), "");
}

TEST(SettingsFormPageFieldTest, the_fields_that_open_a_page_have_a_button)
{
    for (const Field f :
         {Field::SessionPrograms, Field::KeyboardLayouts,
          Field::KeyboardShortcuts, Field::Plugins, Field::Commands}) {
        SettingsForm form = make();
        form.set_section(SettingsForm::section_of(f));
        EXPECT_TRUE(SettingsForm::opens_list(f));
        EXPECT_FALSE(SettingsForm::is_choice(f));
        EXPECT_STRNE(SettingsForm::button_label(f), "");
        EXPECT_NE(form.summary(f), "");
        const Rect text = form.field_rect(f);
        const Rect button = form.button_rect(f);
        EXPECT_LT(text.x + text.width, button.x);
        EXPECT_EQ(button.y, text.y);
        EXPECT_EQ(button.x + button.width,
                  500 - SettingsForm::Metrics().margin);
        // the note is under the button too
        EXPECT_EQ(form.note_rect(f).x + form.note_rect(f).width,
                  button.x + button.width);
    }
}

TEST(SettingsFormPageFieldTest, only_the_button_opens_the_page)
{
    SettingsForm form = make();
    form.set_section(SettingsForm::Section::Session);

    EXPECT_FALSE(click(form, form.field_rect(Field::SessionPrograms)));
    EXPECT_EQ(form.view(), View::Form);
    EXPECT_TRUE(click(form, form.button_rect(Field::SessionPrograms)));
    EXPECT_EQ(form.view(), View::Programs);
}

TEST(SettingsFormPageFieldTest, the_other_fields_have_no_summary)
{
    const SettingsForm form = make();

    EXPECT_FALSE(SettingsForm::opens_list(Field::Font));
    EXPECT_FALSE(SettingsForm::opens_list(Field::Theme));
    EXPECT_STREQ(SettingsForm::button_label(Field::Font), "Choose…");
    EXPECT_STREQ(SettingsForm::button_label(Field::Theme), "");
    EXPECT_EQ(form.summary(Field::Theme), "");
}

TEST(SettingsFormPageFieldTest, the_summary_is_the_one_of_the_field)
{
    const SettingsForm form = make();

    EXPECT_EQ(form.summary(Field::SessionPrograms), form.programs_summary());
    EXPECT_EQ(form.summary(Field::KeyboardLayouts), form.layouts_summary());
    EXPECT_EQ(form.summary(Field::Commands), form.commands_summary());
    EXPECT_EQ(form.summary(Field::KeyboardShortcuts), "12 shortcuts");
}

TEST(SettingsFormPluginsTest, a_failed_save_is_told_over_a_broken_plugin)
{
    SettingsForm form = make_plugins();
    std::vector<SettingsForm::PluginRow> rows = form.plugins();
    rows[0].reason = "broken";
    form.set_plugins(rows);
    form.open_plugins();
    EXPECT_EQ(form.plugins_problem(), "broken");
    form.reject("Not saved");
    EXPECT_EQ(form.plugins_problem(), "Not saved");
}

TEST(SettingsFormPluginsTest, the_problem_of_another_section_is_told)
{
    SettingsForm form = make_plugins();
    form.open_plugins();
    EXPECT_EQ(form.plugins_problem(), "");

    focus_on(form, Field::Terminal);
    while (form.key(Key::Back)) {}
    form.open_plugins();
    EXPECT_EQ(form.plugins_problem(), form.problem(Field::Terminal));
}

TEST(SettingsFormPluginsTest, a_build_without_plugins_says_so_under_the_list)
{
    SettingsForm form = make_plugins();
    form.set_plugins_supported(false);
    form.open_plugins();
    EXPECT_EQ(form.plugins_problem(),
              "This build has no Lua: the plugins do not run.");
}

TEST(SettingsFormPluginsTest, a_long_origin_does_not_push_the_name_out)
{
    // both fit
    EXPECT_EQ(SettingsForm::plugin_origin_width(300, 100, 150), 150);
    // the name comes first
    EXPECT_EQ(SettingsForm::plugin_origin_width(300, 160, 200), 140);
    // but the origin keeps a third of the room
    EXPECT_EQ(SettingsForm::plugin_origin_width(300, 290, 200), 100);
    EXPECT_EQ(SettingsForm::plugin_origin_width(300, 290, 50), 50);
    EXPECT_EQ(SettingsForm::plugin_origin_width(-5, 100, 50), 0);
}

TEST(SettingsFormClockTest, the_clock_is_in_the_center_left_or_right)
{
    SettingsForm form(V("Gamma", "xterm -e", "1"), families,
                      SettingsForm::Metrics());

    EXPECT_EQ(SettingsForm::section_of(Field::ClockPosition),
              SettingsForm::Section::PanelDock);
    EXPECT_TRUE(SettingsForm::is_choice(Field::ClockPosition));
    EXPECT_STRNE(SettingsForm::hint(Field::ClockPosition), "");
    EXPECT_EQ(form.values().clock_position, "");
    EXPECT_EQ(form.problem(Field::ClockPosition), "");

    SettingsForm::Values initial = V("Gamma", "xterm -e", "1");
    initial.clock_position = " left ";
    EXPECT_EQ(SettingsForm(initial, families, SettingsForm::Metrics())
                      .clean_values()
                      .clock_position,
              "left");
    initial.clock_position = "top";
    EXPECT_NE(SettingsForm(initial, families, SettingsForm::Metrics())
                      .problem(Field::ClockPosition),
              "");
}

TEST(SettingsFormClockTest, the_week_starts_with_monday_or_sunday)
{
    SettingsForm form(V("Gamma", "xterm -e", "1"), families,
                      SettingsForm::Metrics());

    EXPECT_EQ(SettingsForm::section_of(Field::WeekStart),
              SettingsForm::Section::PanelDock);
    EXPECT_TRUE(SettingsForm::is_choice(Field::WeekStart));
    EXPECT_STRNE(SettingsForm::hint(Field::WeekStart), "");
    EXPECT_EQ(form.values().week_start, "");
    EXPECT_EQ(form.problem(Field::WeekStart), "");

    SettingsForm::Values initial = V("Gamma", "xterm -e", "1");
    initial.week_start = " sunday ";
    EXPECT_EQ(SettingsForm(initial, families, SettingsForm::Metrics())
                      .clean_values()
                      .week_start,
              "sunday");
    initial.week_start = "friday";
    EXPECT_NE(SettingsForm(initial, families, SettingsForm::Metrics())
                      .problem(Field::WeekStart),
              "");
}

TEST(SettingsFormClockTest, the_count_of_notifications_is_auto_always_or_never)
{
    SettingsForm form(V("Gamma", "xterm -e", "1"), families,
                      SettingsForm::Metrics());

    EXPECT_EQ(SettingsForm::section_of(Field::Notifications),
              SettingsForm::Section::PanelDock);
    EXPECT_TRUE(SettingsForm::is_choice(Field::Notifications));
    EXPECT_STRNE(SettingsForm::hint(Field::Notifications), "");
    EXPECT_EQ(form.values().notifications, "");
    EXPECT_EQ(form.problem(Field::Notifications), "");

    SettingsForm::Values initial = V("Gamma", "xterm -e", "1");
    initial.notifications = " always ";
    EXPECT_EQ(SettingsForm(initial, families, SettingsForm::Metrics())
                      .clean_values()
                      .notifications,
              "always");
    initial.notifications = "sometimes";
    EXPECT_NE(SettingsForm(initial, families, SettingsForm::Metrics())
                      .problem(Field::Notifications),
              "");
}

// The default applications: folders, web and pictures

namespace {

const SettingsForm::AppOption browser_a = {"a.desktop", "Alpha Browser"};
const SettingsForm::AppOption browser_b = {"b.desktop", "Beta Browser"};

SettingsForm
default_apps_form(const SettingsForm::Values& v = V("Gamma", "xterm -e", "1"))
{
    SettingsForm form = make(v);
    form.set_applications(Field::WebBrowser, {browser_a, browser_b});
    return form;
}

} // namespace

TEST(SettingsFormDefaultAppsTest, the_fields_are_in_the_applications_section)
{
    EXPECT_EQ(SettingsForm::section_fields(SettingsForm::Section::Applications),
              (std::vector<Field>{Field::Terminal, Field::FileManager,
                                  Field::WebBrowser, Field::ImageViewer,
                                  Field::Xsettings, Field::GtkTheme,
                                  Field::GtkThemeDark}));
    for (const Field f :
         {Field::FileManager, Field::WebBrowser, Field::ImageViewer}) {
        EXPECT_TRUE(SettingsForm::is_choice(f));
        EXPECT_STRNE(SettingsForm::hint(f), "");
    }
}

TEST(SettingsFormDefaultAppsTest, a_choice_goes_through_the_applications)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.web_browser = "a.desktop";
    SettingsForm form = default_apps_form(v);

    EXPECT_EQ(form.choice_label(Field::WebBrowser), "Alpha Browser");
    focus_on(form, Field::WebBrowser);
    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.text(Field::WebBrowser), "b.desktop");
    EXPECT_EQ(form.choice_label(Field::WebBrowser), "Beta Browser");
    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.text(Field::WebBrowser), "a.desktop");
    EXPECT_EQ(form.clean_values().web_browser, "a.desktop");
}

TEST(SettingsFormDefaultAppsTest,
     a_program_that_is_not_offered_is_shown_until_another_is_chosen)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.web_browser = "old.desktop";
    SettingsForm form = default_apps_form(v);

    EXPECT_EQ(form.choice_label(Field::WebBrowser), "old.desktop");
    focus_on(form, Field::WebBrowser);
    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.text(Field::WebBrowser), "a.desktop");
    // it is not offered, so the way back wraps around the offered ones
    EXPECT_TRUE(form.key(Key::Left));
    EXPECT_EQ(form.text(Field::WebBrowser), "b.desktop");
}

TEST(SettingsFormDefaultAppsTest, none_is_shown_when_nothing_opens_the_type)
{
    const SettingsForm form = make();

    EXPECT_EQ(form.text(Field::FileManager), "");
    EXPECT_EQ(form.choice_label(Field::FileManager), "None");
    EXPECT_TRUE(form.problem(Field::FileManager).empty());
}

TEST(SettingsFormDefaultAppsTest, the_applications_of_one_field_are_its_own)
{
    SettingsForm form = default_apps_form();
    form.set_applications(Field::ImageViewer, {{"v.desktop", "Viewer"}});
    focus_on(form, Field::ImageViewer);

    EXPECT_TRUE(form.key(Key::Right));
    EXPECT_EQ(form.text(Field::ImageViewer), "v.desktop");
    EXPECT_EQ(form.text(Field::WebBrowser), "");
}

TEST(SettingsFormDefaultAppsTest, only_a_field_of_a_kind_takes_applications)
{
    SettingsForm form = default_apps_form();
    form.set_applications(Field::Terminal, {{"x.desktop", "X"}});
    EXPECT_EQ(form.text(Field::Terminal), "xterm -e");
}

TEST(SettingsFormDefaultAppsTest, the_values_have_the_three_programs)
{
    SettingsForm::Values v = V("Gamma", "xterm -e", "1");
    v.file_manager = "f.desktop";
    v.web_browser = " a.desktop ";
    v.image_viewer = "v.desktop";
    const SettingsForm form = default_apps_form(v);

    EXPECT_EQ(form.values().file_manager, "f.desktop");
    EXPECT_EQ(form.values().web_browser, " a.desktop ");
    EXPECT_EQ(form.clean_values().web_browser, "a.desktop");
    EXPECT_EQ(form.clean_values().image_viewer, "v.desktop");
}

TEST(SettingsFormDefaultAppsTest,
     a_value_that_is_not_a_desktop_file_is_a_problem)
{
    for (const char* wrong :
         {"a", "a/b.desktop", "a;b.desktop", "-x.desktop"}) {
        SettingsForm::Values v = V("Gamma", "xterm -e", "1");
        v.file_manager = wrong;
        const SettingsForm form = make(v);
        EXPECT_FALSE(form.problem(Field::FileManager).empty()) << wrong;
        EXPECT_FALSE(form.problem().empty()) << wrong;
    }
}

TEST(SettingsFormKeyForTest, the_keys_of_the_keyboard_are_the_keys_of_the_form)
{
    const std::pair<unsigned long, Key> expected[] = {
            {XK_Up, Key::Up},          {XK_Down, Key::Down},
            {XK_Left, Key::Left},      {XK_Right, Key::Right},
            {XK_Delete, Key::Delete},  {XK_KP_Delete, Key::Delete},
            {XK_Page_Up, Key::PageUp}, {XK_Page_Down, Key::PageDown},
            {XK_Home, Key::Home},      {XK_End, Key::End},
            {XK_Return, Key::Return},  {XK_KP_Enter, Key::Return},
            {XK_BackSpace, Key::Back}, {XK_Escape, Key::Escape},
            {XK_Tab, Key::Tab},        {XK_ISO_Left_Tab, Key::BackTab}};
    for (const auto& [keysym, key] : expected) {
        EXPECT_EQ(SettingsForm::key_for(keysym, false), key) << keysym;
    }
}

TEST(SettingsFormKeyForTest, the_shift_turns_tab_back)
{
    EXPECT_EQ(SettingsForm::key_for(XK_Tab, true), Key::BackTab);
    EXPECT_EQ(SettingsForm::key_for(XK_Down, true), Key::Down);
}

TEST(SettingsFormKeyForTest, a_letter_is_text_and_not_a_key)
{
    EXPECT_FALSE(SettingsForm::key_for(XK_a, false));
    EXPECT_FALSE(SettingsForm::key_for(XK_space, true));
}

TEST(SettingsFormKeyForTest,
     with_the_control_the_pages_and_the_tab_change_the_section)
{
    EXPECT_EQ(SettingsForm::section_key_for(XK_Page_Down, false),
              Key::NextSection);
    EXPECT_EQ(SettingsForm::section_key_for(XK_Tab, false), Key::NextSection);
    EXPECT_EQ(SettingsForm::section_key_for(XK_Page_Up, false),
              Key::PrevSection);
    EXPECT_EQ(SettingsForm::section_key_for(XK_ISO_Left_Tab, false),
              Key::PrevSection);
    EXPECT_EQ(SettingsForm::section_key_for(XK_Tab, true), Key::PrevSection);
    EXPECT_EQ(SettingsForm::section_key_for(XK_Page_Down, true),
              Key::PrevSection);
}

TEST(SettingsFormKeyForTest, no_other_key_changes_the_section)
{
    EXPECT_FALSE(SettingsForm::section_key_for(XK_Home, false));
    EXPECT_FALSE(SettingsForm::section_key_for(XK_a, true));
}

TEST(SettingsFormStartSizeTest, the_window_starts_at_the_size_of_the_scale)
{
    const auto size = SettingsForm::start_size(1, 500, 300, 3000, 2000);

    EXPECT_EQ(size.width, 560);
    EXPECT_EQ(size.height, 600);
    EXPECT_EQ(size.min_width, 504);
    EXPECT_EQ(size.min_height, 300);
}

TEST(SettingsFormStartSizeTest, a_bigger_scale_makes_a_bigger_window)
{
    const auto size = SettingsForm::start_size(2, 500, 300, 3000, 2000);

    EXPECT_EQ(size.width, 1120);
    EXPECT_EQ(size.height, 1200);
    EXPECT_EQ(size.min_width, 1008);
}

TEST(SettingsFormStartSizeTest,
     a_form_higher_than_the_start_makes_the_window_higher)
{
    EXPECT_EQ(SettingsForm::start_size(1, 900, 300, 3000, 2000).height, 900);
}

TEST(SettingsFormStartSizeTest,
     a_low_screen_limits_the_height_and_the_form_scrolls)
{
    // four fifths of the screen, with room for the title bar and the panel
    EXPECT_EQ(SettingsForm::start_size(1, 900, 300, 3000, 500).height, 400);
}

TEST(SettingsFormStartSizeTest, the_window_is_never_lower_than_the_least_height)
{
    EXPECT_EQ(SettingsForm::start_size(1, 900, 450, 3000, 400).height, 450);
}

TEST(SettingsFormStartSizeTest,
     a_narrow_screen_limits_the_width_and_the_least_one)
{
    const auto size = SettingsForm::start_size(1, 500, 300, 400, 2000);

    EXPECT_EQ(size.width, 400);
    EXPECT_EQ(size.min_width, 400);
}
