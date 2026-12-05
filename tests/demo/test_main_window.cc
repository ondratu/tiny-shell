#include "helpers.h"

#include "demo/main_window.h"

TEST(DemoMainWindowTest, it_has_the_names_by_which_it_is_found)
{
    const tiny::demo::MainWindow window(tiny::get_display());
    XClassHint hint = {};
    ASSERT_NE(XGetClassHint(tiny::get_display(), window.get_window(), &hint),
              0);
    EXPECT_STREQ(hint.res_name, "tiny-demo");
    EXPECT_STREQ(hint.res_class, "TinyDemo");
    XFree(hint.res_name);
    XFree(hint.res_class);
}

TEST(DemoMainWindowTest, it_shows_the_background_of_the_theme)
{
    tiny::demo::MainWindow window(tiny::get_display());
    window.show();
    const Image shown(window.get_window(), window.get_width(),
                      window.get_height());
    EXPECT_EQ(shown.at(5, 5), tiny::theme.widget.get_bg(static_cast<uint8_t>(
                                      tiny::Style::State::Normal)));
}

TEST(DemoMainWindowTest, it_takes_the_colors_of_another_variant)
{
    tiny::demo::MainWindow window(tiny::get_display());
    window.show();
    for (const tiny::Variant variant :
         {tiny::Variant::Light, tiny::Variant::Dark}) {
        tiny::theme.set_variant(variant);
        window.restyle();
        const Image shown(window.get_window(), window.get_width(),
                          window.get_height());
        EXPECT_EQ(shown.at(5, 5),
                  tiny::theme.widget.get_bg(
                          static_cast<uint8_t>(tiny::Style::State::Normal)));
    }
}

TEST(DemoMainWindowTest, control_q_and_control_w_close_it)
{
    for (const KeySym key : {KeySym{XK_q}, KeySym{XK_w}}) {
        tiny::demo::MainWindow window(tiny::get_display());
        XEvent plain = key_event(window.get_window(), key);
        window.dispatch(plain);
        EXPECT_TRUE(window.is_running());
        XEvent control =
                key_event(window.get_window(), key, KeyPress, ControlMask);
        window.dispatch(control);
        EXPECT_FALSE(window.is_running());
    }
}
