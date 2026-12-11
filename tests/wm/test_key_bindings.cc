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
    const KeyBindings::Id id = keys.add(
            XF86XK_AudioRaiseVolume, [&raised](bool) { ++raised; }, error);
    ASSERT_NE(id, 0) << error;

    EXPECT_TRUE(keys.press(press_of(XF86XK_AudioRaiseVolume)));
    EXPECT_TRUE(keys.press(press_of(XF86XK_AudioRaiseVolume, Mod2Mask)))
            << "Num Lock does not matter";
    EXPECT_FALSE(keys.press(press_of(XF86XK_AudioRaiseVolume, ControlMask)))
            << "with Ctrl it is another shortcut";
    EXPECT_TRUE(keys.press(press_of(XF86XK_AudioRaiseVolume, 1U << 13)))
            << "the second layout does not matter";
    EXPECT_FALSE(keys.press(press_of(XF86XK_AudioLowerVolume)));
    EXPECT_EQ(raised, 3);
}

TEST(KeyBindingsTest, the_key_is_grabbed_until_it_is_removed)
{
    // a key that the keyboard of every Xvfb has (not the brightness on BSD)
    KeyBindings keys(tiny::get_display(), root_window());
    std::string error;
    const KeyBindings::Id id = keys.add(XF86XK_AudioNext, [](bool) {}, error);
    ASSERT_NE(id, 0) << error;
    XSync(tiny::get_display(), False);

    OtherProgram other;
    EXPECT_FALSE(other.grab(XF86XK_AudioNext)) << "the shell has it";
    keys.remove(id);
    XSync(tiny::get_display(), False);
    EXPECT_TRUE(other.grab(XF86XK_AudioNext)) << "given back";
    other.release(XF86XK_AudioNext);
    EXPECT_FALSE(keys.press(press_of(XF86XK_AudioNext)));
    keys.remove(id); // again: nothing happens
}

TEST(KeyBindingsTest, a_key_of_another_program_is_not_taken)
{
    OtherProgram other;
    ASSERT_TRUE(other.grab(XF86XK_AudioMute));
    {
        KeyBindings keys(tiny::get_display(), root_window());
        std::string error;
        EXPECT_EQ(keys.add(XF86XK_AudioMute, [](bool) {}, error), 0);
        EXPECT_EQ(error, "another program has the key");
        EXPECT_FALSE(keys.press(press_of(XF86XK_AudioMute)));
    }
    other.release(XF86XK_AudioMute);
    // the shell holds none of the combinations that it got before it failed
    KeyBindings keys(tiny::get_display(), root_window());
    std::string error;
    EXPECT_NE(keys.add(XF86XK_AudioMute, [](bool) {}, error), 0) << error;
}

TEST(KeyBindingsTest, only_one_binding_has_a_key_and_only_special_keys)
{
    KeyBindings keys(tiny::get_display(), root_window());
    std::string error;
    ASSERT_NE(keys.add(XF86XK_AudioMicMute, [](bool) {}, error), 0) << error;
    EXPECT_EQ(keys.add(XF86XK_AudioMicMute, [](bool) {}, error), 0);
    EXPECT_EQ(error, "another plugin has the key");
    EXPECT_EQ(keys.add(XK_a, [](bool) {}, error), 0);
    EXPECT_EQ(error, "not a special key");
    EXPECT_EQ(keys.add(XK_Tab, [](bool) {}, error), 0);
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
            [&](bool) {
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
                      keysym, [&calls](bool) { ++calls; }, error),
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

TEST(KeyBindingsTest, two_keysyms_of_one_key_share_its_grab)
{
    ::Display* display = tiny::get_display();
    const KeyCode code = XKeysymToKeycode(display, XF86XK_AudioPlay);
    if (code == 0 || XKeysymToKeycode(display, XF86XK_RockerDown) != 0) {
        GTEST_SKIP() << "the keyboard is not as expected";
    }
    // XF86RockerDown in the second group of the key of XF86AudioPlay
    int per_key = 0;
    KeySym* old = XGetKeyboardMapping(display, code, 1, &per_key);
    ASSERT_NE(old, nullptr);
    std::vector<KeySym> before(old, old + per_key);
    XFree(old);
    std::vector<KeySym> changed = before;
    if (changed.size() < 3) {
        changed.resize(3, NoSymbol);
    }
    changed[2] = XF86XK_RockerDown;
    XChangeKeyboardMapping(display, code, static_cast<int>(changed.size()),
                           changed.data(), 1);
    XSync(display, False);

    {
        KeyBindings keys(display, root_window());
        std::string error;
        int played = 0;
        int rocked = 0;
        const KeyBindings::Id play = keys.add(
                XF86XK_AudioPlay, [&played](bool) { ++played; }, error);
        ASSERT_NE(play, 0) << error;
        ASSERT_NE(keys.add(
                          XF86XK_RockerDown, [&rocked](bool) { ++rocked; },
                          error),
                  0)
                << error;

        XKeyEvent event = press_of(XF86XK_AudioPlay);
        EXPECT_TRUE(keys.press(event));
        event.state = 1U << 13; // the second group
        EXPECT_TRUE(keys.press(event));
        EXPECT_EQ(played, 1);
        EXPECT_EQ(rocked, 1);

        keys.remove(play);
        XSync(display, False);
        OtherProgram other;
        EXPECT_FALSE(other.grab(XF86XK_RockerDown))
                << "the grab stays for the other keysym";
    }

    XChangeKeyboardMapping(display, code, per_key, before.data(), 1);
    XSync(display, False);
}

TEST(KeyBindingsTest, a_held_key_tells_its_repeats)
{
    KeyBindings keys(tiny::get_display(), root_window());
    std::vector<bool> repeats;
    std::string error;
    ASSERT_NE(keys.add(
                      XF86XK_AudioMute,
                      [&repeats](bool repeat) { repeats.push_back(repeat); },
                      error),
              0)
            << error;
    const auto at = [](KeySym keysym, int type, Time time) {
        XKeyEvent event = key_event(root_window(), keysym, type, 0).xkey;
        event.time = time;
        return event;
    };
    keys.press(at(XF86XK_AudioMute, KeyPress, 100));
    // the repeat of X: a release and a press of the same time
    keys.release(at(XF86XK_AudioMute, KeyRelease, 760));
    keys.press(at(XF86XK_AudioMute, KeyPress, 760));
    // the detectable repeat of XKB: presses only
    keys.press(at(XF86XK_AudioMute, KeyPress, 800));
    // let go, pressed again
    keys.release(at(XF86XK_AudioMute, KeyRelease, 830));
    keys.press(at(XF86XK_AudioMute, KeyPress, 1000));
    EXPECT_EQ(repeats, (std::vector<bool>{false, true, true, false}));
}

TEST(KeyBindingsTest, a_key_given_back_while_it_is_down_is_not_held)
{
    KeyBindings keys(tiny::get_display(), root_window());
    std::vector<bool> repeats;
    const auto note = [&repeats](bool repeat) { repeats.push_back(repeat); };
    std::string error;
    const KeyBindings::Id id = keys.add(XF86XK_AudioMute, note, error);
    ASSERT_NE(id, 0) << error;
    keys.press(key_event(root_window(), XF86XK_AudioMute, KeyPress, 0).xkey);
    keys.remove(id); // its release never comes
    ASSERT_NE(keys.add(XF86XK_AudioMute, note, error), 0) << error;
    keys.press(key_event(root_window(), XF86XK_AudioMute, KeyPress, 0).xkey);
    EXPECT_EQ(repeats, (std::vector<bool>{false, false}));
}

TEST(KeyBindingsTest, a_key_that_an_old_xlib_does_not_know_by_name_is_found)
{
    EXPECT_EQ(KeyBindings::keysym_of("XF86AudioMicMute"), 0x1008FFB2UL);
    EXPECT_EQ(KeyBindings::keysym_of("XF86AudioMute"),
              static_cast<KeySym>(XF86XK_AudioMute));
    EXPECT_EQ(KeyBindings::keysym_of("XF86NoSuchKeyYet"),
              static_cast<KeySym>(NoSymbol));
}
