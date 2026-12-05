#include "helpers.h"

#include <string>
#include <utility>
#include <vector>

#include "demo/main_window.h"

using namespace tiny::demo;

namespace {

class DemoMainWindowTest : public ::testing::Test {
  protected:
    std::vector<Row> rows()
    {
        return {{"Thing",
                 {{"Do", "thing do"}, {"Undo", "thing undo"}},
                 std::nullopt,
                 "thing.",
                 ""},
                {"State",
                 {},
                 Row::Toggle{"state on", "state off", [this] { return on; }},
                 "",
                 ""}};
    }

    //! A click of the left button in the widget
    static void click(const tiny::Widget& widget)
    {
        send(widget, EnterNotify);
        XEvent release = make_event(ButtonRelease);
        release.xbutton.button = Button1;
        release.xbutton.x = 2;
        release.xbutton.y = 2;
        send(widget.get_window(), release);
    }

    //! The window needs the fonts when it is made
    struct Fonts {
        Fonts() { tiny::theme.init(); }
    };

    Fonts fonts;
    bool on = false;
    std::vector<std::string> commands;
    std::vector<Done> waiting;
    MainWindow window{tiny::get_display(), rows(),
                      [this](const std::string& command, const Done& done) {
                          commands.push_back(command);
                          waiting.push_back(done);
                      }};
};

} // namespace

TEST_F(DemoMainWindowTest, it_has_the_names_by_which_it_is_found)
{
    XClassHint hint = {};
    ASSERT_NE(XGetClassHint(tiny::get_display(), window.get_window(), &hint),
              0);
    EXPECT_STREQ(hint.res_name, "tiny-demo");
    EXPECT_STREQ(hint.res_class, "TinyDemo");
    XFree(hint.res_name);
    XFree(hint.res_class);
}

TEST_F(DemoMainWindowTest, it_shows_the_background_of_the_theme)
{
    for (const tiny::Variant variant :
         {tiny::Variant::Light, tiny::Variant::Dark}) {
        tiny::theme.set_variant(variant);
        window.show();
        window.restyle(); // paints and copies to the window
        const Image shown(window.get_window(), window.get_width(),
                          window.get_height());
        EXPECT_EQ(shown.at(2, 2),
                  tiny::theme.widget.get_bg(
                          static_cast<uint8_t>(tiny::Style::State::Normal)));
    }
}

TEST_F(DemoMainWindowTest, a_button_runs_its_command_and_shows_the_result)
{
    ASSERT_NE(window.button(0, 1), nullptr);
    EXPECT_EQ(window.button(0, 2), nullptr);
    EXPECT_EQ(window.toggle(0), nullptr);
    click(*window.button(0, 1));
    EXPECT_EQ(commands, std::vector<std::string>{"thing undo"});
    EXPECT_EQ(window.status(0), "\xE2\x80\xA6");
    waiting.back()(Result::ok(Json::object().set("id", 1)));
    EXPECT_EQ(window.status(0), R"(ok {"id":1})");
    EXPECT_EQ(window.get_detail(), "thing undo\nok {\"id\":1}");
    click(*window.button(0, 0));
    waiting.back()(Result::fail("it broke"));
    EXPECT_EQ(window.status(0), "fail: it broke {}");
}

TEST_F(DemoMainWindowTest, a_switch_follows_its_feature)
{
    const tiny::Switch& control = *window.toggle(1);
    EXPECT_FALSE(control.is_on());
    click(control);
    EXPECT_EQ(commands, std::vector<std::string>{"state on"});
    window.sync(); // the command waits: the switch stays as it was clicked
    EXPECT_TRUE(control.is_on());
    waiting.back()(Result::fail("no")); // the feature is still off
    EXPECT_FALSE(control.is_on());

    on = true; // a script did it
    window.sync();
    EXPECT_TRUE(control.is_on());
    click(control);
    EXPECT_EQ(commands.back(), "state off");
}

TEST_F(DemoMainWindowTest, an_event_is_shown_in_the_row_of_its_feature)
{
    window.tell("thing.happened", Json::object().set("id", 2));
    EXPECT_EQ(window.status(0), R"(thing.happened {"id":2})");
    window.tell("other.happened", Json::object());
    EXPECT_EQ(window.status(0), R"(thing.happened {"id":2})");
    EXPECT_EQ(window.status(1), "");
}

TEST_F(DemoMainWindowTest, a_row_may_take_only_the_events_with_a_mark)
{
    MainWindow marked(tiny::get_display(),
                      {{"One", {}, std::nullopt, "thing.", R"("kind":"a")"},
                       {"Two", {}, std::nullopt, "thing.", R"("kind":"b")"}},
                      [](const std::string&, const Done&) {});
    marked.tell("thing.happened", Json::object().set("kind", "b"));
    EXPECT_EQ(marked.status(0), "");
    EXPECT_EQ(marked.status(1), R"(thing.happened {"kind":"b"})");
}

TEST_F(DemoMainWindowTest, a_long_result_is_kept_whole_and_shown_below)
{
    window.show();
    click(*window.button(0, 0));
    std::string reason;
    for (int i = 0; i < 400; ++i) {
        reason += "long ";
    }
    waiting.back()(Result::fail(reason));
    window.restyle();
    EXPECT_NE(window.status(0).find(reason), std::string::npos);
    EXPECT_NE(window.get_detail().find(reason), std::string::npos);
}

TEST_F(DemoMainWindowTest, the_texts_take_the_width_of_the_window)
{
    XEvent resized = make_event(ConfigureNotify);
    resized.xany.display = tiny::get_display();
    resized.xany.window = window.get_window();
    resized.xconfigure.width = window.get_width() + 100;
    resized.xconfigure.height = window.get_height();
    window.dispatch(resized);
    EXPECT_EQ(window.get_width(), resized.xconfigure.width);
}

TEST_F(DemoMainWindowTest, control_q_and_control_w_close_it)
{
    for (const KeySym key : {KeySym{XK_q}, KeySym{XK_w}}) {
        MainWindow other(tiny::get_display(), {},
                         [](const std::string&, const Done&) {});
        XEvent plain = key_event(other.get_window(), key);
        other.dispatch(plain);
        EXPECT_TRUE(other.is_running());
        XEvent control =
                key_event(other.get_window(), key, KeyPress, ControlMask);
        other.dispatch(control);
        EXPECT_FALSE(other.is_running());
    }
}
