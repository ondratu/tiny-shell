#include "helpers.h"

#include <X11/Xatom.h>

#include <optional>
#include <string>
#include <vector>

#include "demo/loop.h"
#include "demo/tray.h"
#include "demo/x_props.h"
#include "demo/xembed_icon.h"
#include "theme.h"

using namespace std::chrono_literals;
using namespace tiny::demo;

namespace {

Atom tray_selection()
{
    const tiny::Display& display = tiny::get_display();
    const std::string name =
            "_NET_SYSTEM_TRAY_S" +
            std::to_string(DefaultScreen(static_cast<::Display*>(display)));
    return XInternAtom(display, name.c_str(), False);
}

//! A system tray written by hand: it owns the selection and embeds what asks
class StandInTray {
  public:
    StandInTray():
        window(XCreateSimpleWindow(tiny::get_display(), root_window(), 0, 0,
                                   100, 30, 0, 0, 0x336699))
    {
        const tiny::Display& display = tiny::get_display();
        XSetSelectionOwner(display, tray_selection(), window, CurrentTime);
        XMapWindow(display, window);
        events.connect(ClientMessage, window,
                       [this](const XEvent& e) { dock(e.xclient); });
    }

    ~StandInTray() { destroy(); }

    StandInTray(const StandInTray&) = delete;
    StandInTray& operator=(const StandInTray&) = delete;

    void destroy()
    {
        if (window != None) {
            XDestroyWindow(tiny::get_display(), window);
            window = None;
        }
    }

    void set_visual(VisualID id) const
    {
        const tiny::Display& display = tiny::get_display();
        const unsigned long value = id;
        XChangeProperty(display, window,
                        XInternAtom(display, "_NET_SYSTEM_TRAY_VISUAL", False),
                        XA_VISUALID, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(&value), 1);
    }

    //! Give the icon back to the root, as XEMBED ends an embedding
    void release() const
    {
        XUnmapWindow(tiny::get_display(), icon);
        XReparentWindow(tiny::get_display(), icon, root_window(), 0, 0);
    }

    ::Window window;
    ::Window icon = None; //!< what asked to be docked
    long opcode = -1;
    bool takes = true;    //!< embeds what asks
    bool notifies = true; //!< says that it did

  private:
    void dock(const XClientMessageEvent& e)
    {
        const tiny::Display& display = tiny::get_display();
        EXPECT_EQ(e.message_type, display._NET_SYSTEM_TRAY_OPCODE);
        opcode = e.data.l[1];
        icon = static_cast<::Window>(e.data.l[2]);
        if (!takes) {
            return;
        }
        XReparentWindow(display, icon, window, 2, 2);
        XMapWindow(display, icon);
        if (notifies) {
            XEvent notify = make_event(ClientMessage);
            notify.xclient.window = icon;
            notify.xclient.message_type = display._XEMBED;
            notify.xclient.format = 32;
            notify.xclient.data.l[3] = static_cast<long>(window);
            XSendEvent(display, icon, False, NoEventMask, &notify);
        }
    }

    tiny::EventConnections events;
};

class XEmbedTest : public ::testing::Test {
  protected:
    XEmbedTest() { tiny::theme.init(); }

    Done keep()
    {
        return [this](const Result& result) { results.push_back(result); };
    }

    //! The result of `add`, served by the loop
    Result add()
    {
        const size_t before = results.size();
        icon.add(keep());
        return wait(before);
    }

    Result wait(size_t before)
    {
        for (int i = 0; i < 200 && results.size() == before; ++i) {
            serve();
            loop.get_timers().run_due(tiny::Timers::Clock::now() + 1s);
        }
        if (results.size() == before) {
            ADD_FAILURE() << "no result";
            return Result::error("none");
        }
        return results.back();
    }

    //! The events of X that are on their way
    void serve()
    {
        XSync(tiny::get_display(), False);
        for (int i = 0; i < 5; ++i) {
            loop.step(0ms);
            XSync(tiny::get_display(), False);
        }
    }

    void press(unsigned button)
    {
        XEvent e = make_event(ButtonPress);
        e.xbutton.button = button;
        e.xbutton.x_root = 5;
        e.xbutton.y_root = 6;
        send(icon.get_window(), e);
        serve();
    }

    void choose(int entry)
    {
        press(Button3);
        const tiny::LabelButton* button = icon.menu_button(entry);
        ASSERT_NE(button, nullptr);
        send(*button, EnterNotify);
        XEvent release = make_event(ButtonRelease);
        release.xbutton.button = Button1;
        release.xbutton.x = 2;
        release.xbutton.y = 2;
        send(button->get_window(), release);
        serve();
    }

    static ::Window parent_of(::Window window)
    {
        ::Window root = None;
        ::Window parent = None;
        ::Window* below = nullptr;
        unsigned count = 0;
        XQueryTree(tiny::get_display(), window, &root, &parent, &below, &count);
        if (below != nullptr) {
            XFree(below);
        }
        return parent;
    }

    static bool exists(::Window window)
    {
        const XErrorTrap trap(tiny::get_display());
        XWindowAttributes attributes = {};
        XGetWindowAttributes(tiny::get_display(), window, &attributes);
        return !trap.failed();
    }

    Loop loop{tiny::get_display()};
    std::vector<std::string> events;
    XEmbedIcon icon{loop.get_timers(),
                    [this](const std::string& event, const Json& data) {
                        events.push_back(event_line(event, data));
                    }};
    std::vector<Result> results;
};

const std::string removed_by_tray =
        R"({"event":"tray.removed","data":{"kind":"xembed","by":"the tray"}})";

} // namespace

TEST_F(XEmbedTest, without_a_tray_it_is_unsupported)
{
    const Result result = add();
    EXPECT_EQ(result.outcome, Outcome::Unsupported);
    EXPECT_FALSE(icon.active());
}

TEST_F(XEmbedTest, the_icon_asks_to_be_docked_and_is_embedded)
{
    const StandInTray tray;
    const Result result = add();
    ASSERT_EQ(result.outcome, Outcome::Ok) << result.reason;
    EXPECT_TRUE(icon.active());
    EXPECT_EQ(tray.opcode, 0);
    EXPECT_EQ(tray.icon, icon.get_window());
    EXPECT_EQ(parent_of(tray.icon), tray.window);
    const tiny::Display& display = tiny::get_display();
    EXPECT_EQ(get_longs(display, tray.icon, display._XEMBED_INFO,
                        display._XEMBED_INFO),
              (std::vector<unsigned long>{0, 1}));
    EXPECT_EQ(get_text(display, tray.icon, display._NET_WM_NAME,
                       display.UTF8_STRING),
              "Tiny Demo");
    EXPECT_EQ(add().outcome, Outcome::Fail);

    const ::Window made = tray.icon;
    icon.remove(keep());
    EXPECT_EQ(results.back().outcome, Outcome::Ok);
    serve();
    EXPECT_FALSE(exists(made));
    EXPECT_FALSE(icon.active());
    icon.remove(keep());
    EXPECT_EQ(results.back().outcome, Outcome::Fail);
    EXPECT_TRUE(events.empty());           // commands are no events
    EXPECT_EQ(add().outcome, Outcome::Ok); // and again
}

TEST_F(XEmbedTest, the_ring_is_drawn_in_the_icon)
{
    const StandInTray tray;
    ASSERT_EQ(add().outcome, Outcome::Ok);
    serve();
    XImage* image =
            XGetImage(tiny::get_display(), tray.icon, 0, 0, XEmbedIcon::size,
                      XEmbedIcon::size, AllPlanes, ZPixmap);
    ASSERT_NE(image, nullptr);
    EXPECT_EQ(XGetPixel(image, XEmbedIcon::size / 2, 1) & 0xFFFFFF, 0xff7800u);
    // the tray is seen through the hole of the ring
    EXPECT_EQ(XGetPixel(image, XEmbedIcon::size / 2, XEmbedIcon::size / 2) &
                      0xFFFFFF,
              0x336699u);
    XDestroyImage(image);
}

TEST_F(XEmbedTest, the_visual_of_the_tray_is_used)
{
    ::Display* x = tiny::get_display();
    XVisualInfo found = {};
    if (XMatchVisualInfo(x, DefaultScreen(x), 32, TrueColor, &found) == 0) {
        GTEST_SKIP() << "the server has no visual of 32 bits";
    }
    StandInTray tray;
    tray.set_visual(found.visualid);
    tray.takes = false; // a window of the other depth stays in the root
    icon.add(keep());
    serve();
    XWindowAttributes attributes = {};
    XGetWindowAttributes(x, tray.icon, &attributes);
    EXPECT_EQ(attributes.depth, 32);
    EXPECT_EQ(XVisualIDFromVisual(attributes.visual), found.visualid);
    wait(0);
}

TEST_F(XEmbedTest, a_tray_that_does_not_embed_fails_the_command)
{
    StandInTray tray;
    tray.takes = false;
    EXPECT_EQ(add().reason, "the tray did not take the window");
    EXPECT_FALSE(icon.active());
    serve();
    EXPECT_FALSE(exists(tray.icon));
    tray.takes = true;
    tray.notifies = false;
    EXPECT_EQ(add().reason,
              "the tray took the window but sent no XEMBED_EMBEDDED_NOTIFY");
    EXPECT_FALSE(icon.active());
}

TEST_F(XEmbedTest, a_command_waits_for_the_one_before)
{
    const StandInTray tray;
    icon.add(keep());
    icon.add(keep());
    EXPECT_EQ(results.back().reason, "the command before still waits");
    icon.remove(keep());
    EXPECT_EQ(results.back().reason, "the command before still waits");
    EXPECT_EQ(wait(2).outcome, Outcome::Ok);
}

TEST_F(XEmbedTest, a_tray_that_gives_the_icon_back_removes_it)
{
    const StandInTray tray;
    ASSERT_EQ(add().outcome, Outcome::Ok);
    const ::Window made = tray.icon;
    tray.release();
    serve();
    EXPECT_FALSE(icon.active());
    EXPECT_EQ(events, std::vector<std::string>{removed_by_tray});
    EXPECT_FALSE(exists(made));
}

TEST_F(XEmbedTest, a_tray_that_is_destroyed_takes_the_icon_with_it)
{
    StandInTray tray;
    ASSERT_EQ(add().outcome, Outcome::Ok);
    tray.destroy();
    serve();
    EXPECT_FALSE(icon.active());
    EXPECT_EQ(events, std::vector<std::string>{removed_by_tray});
}

TEST_F(XEmbedTest, a_tray_that_goes_while_the_icon_is_added_fails_it)
{
    StandInTray tray;
    tray.notifies = false;
    icon.add(keep());
    serve();
    tray.destroy();
    EXPECT_EQ(wait(0).reason, "the icon went while it was added: the tray");
    EXPECT_TRUE(events.empty());
}

TEST_F(XEmbedTest, the_clicks_become_events)
{
    const StandInTray tray;
    ASSERT_EQ(add().outcome, Outcome::Ok);
    press(Button1);
    press(Button2);
    press(Button4); // the wheel does nothing
    EXPECT_EQ(
            events,
            (std::vector<std::string>{
                    R"({"event":"tray.activated","data":{"kind":"xembed","how":"activate","x":5,"y":6}})",
                    R"({"event":"tray.activated","data":{"kind":"xembed","how":"secondary","x":5,"y":6}})"}));
}

TEST_F(XEmbedTest, the_right_button_opens_the_menu_that_does_what_it_says)
{
    const StandInTray tray;
    ASSERT_EQ(add().outcome, Outcome::Ok);
    EXPECT_EQ(icon.menu_button(TrayMenu::say_hello), nullptr);
    press(Button3);
    ASSERT_NE(icon.menu_button(TrayMenu::checked), nullptr);
    EXPECT_EQ(icon.menu_button(TrayMenu::checked)->get_text(), "Checked");
    EXPECT_EQ(icon.menu_button(TrayMenu::separator), nullptr);
    choose(TrayMenu::say_hello);
    choose(TrayMenu::checked);
    press(Button3);
    EXPECT_EQ(icon.menu_button(TrayMenu::checked)->get_text(), "✓ Checked");
    const ::Window made = tray.icon;
    choose(TrayMenu::remove);
    loop.get_timers().run_due();
    serve();
    EXPECT_FALSE(icon.active());
    EXPECT_FALSE(exists(made));
    EXPECT_EQ(
            events,
            (std::vector<std::string>{
                    R"({"event":"tray.menu","data":{"kind":"xembed","item":"Say hello"}})",
                    R"({"event":"tray.menu","data":{"kind":"xembed","item":"Checked","checked":true}})",
                    R"({"event":"tray.menu","data":{"kind":"xembed","item":"Remove icon"}})",
                    R"({"event":"tray.removed","data":{"kind":"xembed","by":"the menu"}})"}));
}

TEST_F(XEmbedTest, the_command_takes_the_kind)
{
    const StandInTray tray;
    SessionBus session{
            [](std::string&) { return std::unique_ptr<tiny::dbus::Bus>(); }};
    Tray both{session,
              [](std::string&) { return std::unique_ptr<tiny::dbus::Bus>(); },
              loop.get_timers(), [](const std::string&, const Json&) {}};
    Registry registry;
    both.add_commands(registry);
    registry.run("tray add xembed", keep());
    EXPECT_EQ(wait(0).outcome, Outcome::Ok);
    EXPECT_TRUE(both.has_xembed());
    EXPECT_FALSE(both.has_sni());
    registry.run("tray remove kind=xembed", keep());
    EXPECT_EQ(results.back().outcome, Outcome::Ok);
    EXPECT_FALSE(both.has_xembed());
}

TEST_F(XEmbedTest, a_tray_that_resizes_and_destroys_the_icon_is_survived)
{
    StandInTray tray;
    ASSERT_EQ(add().outcome, Outcome::Ok);
    // both are on their way when the first one is handled
    XResizeWindow(tiny::get_display(), tray.icon, 30, 30);
    tray.destroy();
    serve();
    EXPECT_FALSE(icon.active());
    EXPECT_EQ(events, std::vector<std::string>{removed_by_tray});
}

TEST_F(XEmbedTest, a_click_in_the_menu_of_an_icon_that_just_went_is_ignored)
{
    const StandInTray tray;
    ASSERT_EQ(add().outcome, Outcome::Ok);
    press(Button3);
    const tiny::LabelButton* button = icon.menu_button(TrayMenu::say_hello);
    ASSERT_NE(button, nullptr);
    const ::Window entry = button->get_window();
    const ::Window box = button->get_parent_window();
    send(entry, make_event(EnterNotify));
    // the tray gives the icon back, the click is handled before the timers
    XEvent back = make_event(ReparentNotify);
    back.xreparent.window = icon.get_window();
    back.xreparent.parent = root_window();
    send(icon.get_window(), back);
    XWindowAttributes menu = {};
    XGetWindowAttributes(tiny::get_display(), box, &menu);
    EXPECT_EQ(menu.map_state, IsUnmapped);
    XEvent release = make_event(ButtonRelease);
    release.xbutton.button = Button1;
    release.xbutton.x = 2;
    release.xbutton.y = 2;
    send(entry, release);
    EXPECT_EQ(events, std::vector<std::string>{removed_by_tray});
}

TEST_F(XEmbedTest, a_visual_without_alpha_shows_the_background_of_the_tray)
{
    ::Display* x = tiny::get_display();
    const int screen = DefaultScreen(x);
    XVisualInfo wanted = {};
    wanted.screen = screen;
    wanted.depth = DefaultDepth(x, screen);
    int count = 0;
    XVisualInfo* list = XGetVisualInfo(x, VisualScreenMask | VisualDepthMask,
                                       &wanted, &count);
    VisualID other = 0;
    for (int i = 0; i < count; ++i) {
        if (list[i].visualid != XVisualIDFromVisual(DefaultVisual(x, screen))) {
            other = list[i].visualid;
        }
    }
    XFree(list);
    if (other == 0) {
        GTEST_SKIP() << "the server has one visual of this depth only";
    }
    const StandInTray tray;
    tray.set_visual(other);
    ASSERT_EQ(add().outcome, Outcome::Ok);
    serve();
    XImage* image = XGetImage(x, tray.icon, XEmbedIcon::size / 2,
                              XEmbedIcon::size / 2, 1, 1, AllPlanes, ZPixmap);
    ASSERT_NE(image, nullptr);
    EXPECT_EQ(XGetPixel(image, 0, 0) & 0xFFFFFF, 0x336699u);
    XDestroyImage(image);
}

TEST_F(XEmbedTest, the_menu_of_an_icon_at_the_edge_is_on_the_screen)
{
    ::Display* x = tiny::get_display();
    const int wide = DisplayWidth(x, DefaultScreen(x));
    const int high = DisplayHeight(x, DefaultScreen(x));
    const StandInTray tray;
    ASSERT_EQ(add().outcome, Outcome::Ok);
    XEvent e = make_event(ButtonPress);
    e.xbutton.button = Button3;
    e.xbutton.x_root = wide - 1;
    e.xbutton.y_root = high - 10;
    send(icon.get_window(), e);
    serve();
    const tiny::LabelButton* button = icon.menu_button(TrayMenu::say_hello);
    ASSERT_NE(button, nullptr);
    XWindowAttributes menu = {};
    XGetWindowAttributes(x, button->get_parent_window(), &menu);
    EXPECT_LE(menu.x + menu.width + 2 * menu.border_width, wide);
    EXPECT_LE(menu.y + menu.height + 2 * menu.border_width, high - 10);
}
