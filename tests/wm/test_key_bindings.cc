#include "helpers.h"

#include <X11/XF86keysym.h>

#include <string>
#include <vector>

#include "wm/key_bindings.h"

using tiny::wm::KeyBindings;

namespace {

bool other_failed = false;

int note_other_error(::Display*, XErrorEvent*)
{
    other_failed = true;
    return 0;
}

//! Another program: a connection of its own that grabs keys on the root
class OtherProgram {
  public:
    OtherProgram(): display(XOpenDisplay(nullptr)) {}
    ~OtherProgram()
    {
        if (display != nullptr) {
            XCloseDisplay(display);
        }
    }
    OtherProgram(const OtherProgram&) = delete;
    OtherProgram& operator=(const OtherProgram&) = delete;

    //! Whether it could grab the key of the keysym without a modifier; the
    //! grab stays until `release`
    bool grab(KeySym keysym)
    {
        XSync(display, False);
        other_failed = false;
        const XErrorHandler previous = XSetErrorHandler(note_other_error);
        XGrabKey(display, XKeysymToKeycode(display, keysym), 0,
                 XDefaultRootWindow(display), True, GrabModeAsync,
                 GrabModeAsync);
        XSync(display, False);
        XSetErrorHandler(previous);
        return !other_failed;
    }

    void release(KeySym keysym)
    {
        XUngrabKey(display, XKeysymToKeycode(display, keysym), 0,
                   XDefaultRootWindow(display));
        XSync(display, False);
    }

    ::Display* display;
};

XKeyEvent press_of(KeySym keysym, unsigned int state = 0)
{
    return key_event(root_window(), keysym, KeyPress, state).xkey;
}

} // namespace

TEST(KeyBindingsTest, a_special_key_calls_its_function_when_pressed)
{
    KeyBindings keys(tiny::get_display(), root_window());
    int raised = 0;
    std::string error;
    const KeyBindings::Id id =
            keys.add(XF86XK_AudioRaiseVolume, [&raised] { ++raised; }, error);
    ASSERT_NE(id, 0) << error;

    EXPECT_TRUE(keys.press(press_of(XF86XK_AudioRaiseVolume)));
    EXPECT_TRUE(keys.press(press_of(XF86XK_AudioRaiseVolume, Mod2Mask)))
            << "Num Lock does not matter";
    EXPECT_FALSE(keys.press(press_of(XF86XK_AudioRaiseVolume, ControlMask)))
            << "with Ctrl it is another shortcut";
    EXPECT_FALSE(keys.press(press_of(XF86XK_AudioLowerVolume)));
    EXPECT_EQ(raised, 2);
}

TEST(KeyBindingsTest, the_key_is_grabbed_until_it_is_removed)
{
    KeyBindings keys(tiny::get_display(), root_window());
    std::string error;
    const KeyBindings::Id id = keys.add(XF86XK_MonBrightnessUp, [] {}, error);
    ASSERT_NE(id, 0) << error;
    XSync(tiny::get_display(), False);

    OtherProgram other;
    EXPECT_FALSE(other.grab(XF86XK_MonBrightnessUp)) << "the shell has it";
    keys.remove(id);
    XSync(tiny::get_display(), False);
    EXPECT_TRUE(other.grab(XF86XK_MonBrightnessUp)) << "given back";
    other.release(XF86XK_MonBrightnessUp);
    EXPECT_FALSE(keys.press(press_of(XF86XK_MonBrightnessUp)));
    keys.remove(id); // again: nothing happens
}

TEST(KeyBindingsTest, a_key_of_another_program_is_not_taken)
{
    OtherProgram other;
    ASSERT_TRUE(other.grab(XF86XK_AudioMute));
    {
        KeyBindings keys(tiny::get_display(), root_window());
        std::string error;
        EXPECT_EQ(keys.add(XF86XK_AudioMute, [] {}, error), 0);
        EXPECT_EQ(error, "another program has the key");
        EXPECT_FALSE(keys.press(press_of(XF86XK_AudioMute)));
    }
    other.release(XF86XK_AudioMute);
    // the shell holds none of the combinations that it got before it failed
    KeyBindings keys(tiny::get_display(), root_window());
    std::string error;
    EXPECT_NE(keys.add(XF86XK_AudioMute, [] {}, error), 0) << error;
}

TEST(KeyBindingsTest, only_one_binding_has_a_key_and_only_special_keys)
{
    KeyBindings keys(tiny::get_display(), root_window());
    std::string error;
    ASSERT_NE(keys.add(XF86XK_AudioMicMute, [] {}, error), 0) << error;
    EXPECT_EQ(keys.add(XF86XK_AudioMicMute, [] {}, error), 0);
    EXPECT_EQ(error, "another plugin has the key");
    EXPECT_EQ(keys.add(XK_a, [] {}, error), 0);
    EXPECT_EQ(error, "not a special key");
    EXPECT_EQ(keys.add(XK_Tab, [] {}, error), 0);
    EXPECT_TRUE(KeyBindings::is_special(XF86XK_MonBrightnessDown));
    EXPECT_FALSE(KeyBindings::is_special(XK_F2));
}

TEST(KeyBindingsTest, a_binding_may_remove_itself_when_pressed)
{
    KeyBindings keys(tiny::get_display(), root_window());
    std::string error;
    KeyBindings::Id id = 0;
    int calls = 0;
    id = keys.add(
            XF86XK_AudioLowerVolume,
            [&] {
                ++calls;
                keys.remove(id);
            },
            error);
    ASSERT_NE(id, 0) << error;
    EXPECT_TRUE(keys.press(press_of(XF86XK_AudioLowerVolume)));
    EXPECT_FALSE(keys.press(press_of(XF86XK_AudioLowerVolume)));
    EXPECT_EQ(calls, 1);
}

TEST(KeyBindingsTest, a_key_that_comes_with_another_mapping_is_grabbed)
{
    ::Display* display = tiny::get_display();
    const KeySym keysym = XF86XK_RockerUp;
    if (XKeysymToKeycode(display, keysym) != 0) {
        GTEST_SKIP() << "the keyboard has XF86RockerUp already";
    }
    // a key without symbols, to give it the keysym
    int first = 0;
    int last = 0;
    XDisplayKeycodes(display, &first, &last);
    int per_key = 0;
    KeySym* map = XGetKeyboardMapping(display, static_cast<KeyCode>(first),
                                      last - first + 1, &per_key);
    ASSERT_NE(map, nullptr);
    int free_code = 0;
    for (int code = last; code >= first && free_code == 0; --code) {
        bool empty = true;
        for (int i = 0; i < per_key; ++i) {
            empty = empty && map[(code - first) * per_key + i] == NoSymbol;
        }
        if (empty) {
            free_code = code;
        }
    }
    XFree(map);
    if (free_code == 0) {
        GTEST_SKIP() << "no free key in the mapping";
    }

    KeyBindings keys(display, root_window());
    int calls = 0;
    std::string error;
    ASSERT_NE(keys.add(
                      keysym, [&calls] { ++calls; }, error),
              0)
            << "a key that is not there is kept: " << error;

    KeySym symbols[] = {keysym};
    XChangeKeyboardMapping(display, free_code, 1, symbols, 1);
    XSync(display, False);
    keys.regrab();
    XKeyEvent event = press_of(keysym);
    event.keycode = static_cast<unsigned int>(free_code);
    EXPECT_TRUE(keys.press(event));
    EXPECT_EQ(calls, 1);
    OtherProgram other;
    EXPECT_FALSE(other.grab(keysym)) << "grabbed with the new mapping";

    KeySym nothing[] = {NoSymbol};
    XChangeKeyboardMapping(display, free_code, 1, nothing, 1);
    XSync(display, False);
}
