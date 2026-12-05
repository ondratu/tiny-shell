#include "helpers.h"

#include <X11/Xatom.h>

#include <string>
#include <vector>

#include "demo/dialog.h"
#include "demo/x_props.h"
#include "ewmh_stand_in.h"

using namespace tiny::demo;

namespace {

class DialogTest : public ::testing::Test {
  protected:
    DialogTest()
    {
        tiny::theme.init();
        dialogs.add_commands(registry);
        parent = XCreateSimpleWindow(tiny::get_display(), root_window(), 0, 0,
                                     10, 10, 0, 0, 0);
        dialogs.set_parent(parent);
    }

    ~DialogTest() override { XDestroyWindow(tiny::get_display(), parent); }

    //! Start a command; its result is added to `results` when it is there
    void start(const std::string& command)
    {
        registry.run(command, [this](const Result& result) {
            results.push_back(result);
        });
    }

    //! The result of the command, served by the loop
    Result run(const std::string& command)
    {
        const size_t before = results.size();
        start(command);
        return wait(before);
    }

    Result wait(size_t before)
    {
        loop.run_until([&] { return results.size() > before; });
        return results.back();
    }

    ::Window window(const std::string& name) const
    {
        const DialogWindow* found = dialogs.find(name);
        return found == nullptr ? None : found->get_window();
    }

    //! Serve the loop until the event of a closed dialog came
    void until_event()
    {
        loop.run_until([this] { return !events.empty(); });
    }

    Loop loop{tiny::get_display()};
    std::vector<std::string> events;
    Dialogs dialogs{loop, [this](const std::string& event, const Json& data) {
                        events.push_back(event_line(event, data));
                    }};
    Registry registry;
    std::vector<Result> results;
    ::Window parent = None;
};

const std::string closed_dialog =
        R"({"event":"dialog.closed","data":{"name":"dialog"}})";

} // namespace

TEST_F(DialogTest, a_modal_dialog_says_what_it_is_before_it_is_shown)
{
    start("dialog open");
    const tiny::Display& atoms = tiny::get_display();
    const ::Window made = window("dialog");
    ASSERT_NE(made, None);
    ::Window transient = None;
    ASSERT_NE(XGetTransientForHint(atoms, made, &transient), 0);
    EXPECT_EQ(transient, parent);
    EXPECT_EQ(get_longs(atoms, made, atoms._NET_WM_WINDOW_TYPE, XA_ATOM),
              std::vector<unsigned long>{atoms._NET_WM_WINDOW_TYPE_DIALOG});
    EXPECT_EQ(get_longs(atoms, made, atoms._NET_WM_STATE, XA_ATOM),
              std::vector<unsigned long>{atoms._NET_WM_STATE_MODAL});
    // without a window manager nothing can be told about it
    EXPECT_EQ(wait(0).outcome, Outcome::Unsupported);
}

TEST_F(DialogTest, a_dialog_that_is_not_modal_has_no_state)
{
    EXPECT_EQ(run("dialog open plain modal=0").outcome, Outcome::Unsupported);
    const tiny::Display& atoms = tiny::get_display();
    EXPECT_TRUE(get_longs(atoms, window("plain"), atoms._NET_WM_STATE, XA_ATOM)
                        .empty());
    EXPECT_EQ(run("dialog open plain").outcome, Outcome::Fail); // open
    EXPECT_EQ(run("dialog close plain").outcome, Outcome::Ok);
    EXPECT_EQ(window("plain"), None);
    EXPECT_EQ(run("dialog close plain").outcome, Outcome::Fail);
    EXPECT_EQ(run("dialog open modal=maybe").outcome, Outcome::Error);
    EXPECT_TRUE(events.empty()); // a command is not an event
}

TEST_F(DialogTest, the_dialog_has_to_be_above_its_parent)
{
    const EwmhStandIn manager(
            {"_NET_WM_STATE_MODAL", "_NET_CLIENT_LIST_STACKING"});
    start("dialog open");
    manager.stack({parent, window("dialog")});
    manager.activate(window("dialog"));
    const Result good = wait(0);
    EXPECT_EQ(good.outcome, Outcome::Ok) << good.reason;
    EXPECT_NE(good.data.dump().find(R"("focused":true)"), std::string::npos);

    start("dialog open below");
    manager.stack({window("below"), parent});
    const Result bad = wait(1);
    EXPECT_EQ(bad.outcome, Outcome::Fail);
    EXPECT_EQ(bad.reason, "the dialog is below its parent");

    manager.stack({parent});
    const Result missing = run("dialog open unlisted");
    EXPECT_EQ(missing.outcome, Outcome::Fail);
}

TEST_F(DialogTest, a_manager_that_takes_the_modal_state_away_fails)
{
    const EwmhStandIn manager(
            {"_NET_WM_STATE_MODAL", "_NET_CLIENT_LIST_STACKING"});
    start("dialog open");
    manager.stack({parent, window("dialog")});
    XDeleteProperty(tiny::get_display(), window("dialog"),
                    tiny::get_display()._NET_WM_STATE);
    EXPECT_EQ(wait(0).reason, "the modal state is gone");
}

TEST_F(DialogTest, a_manager_that_makes_every_dialog_modal_fails)
{
    const tiny::Display& atoms = tiny::get_display();
    const EwmhStandIn manager(
            {"_NET_WM_STATE_MODAL", "_NET_CLIENT_LIST_STACKING"});
    start("dialog open modal=0");
    manager.stack({parent, window("dialog")});
    const Atom state = atoms._NET_WM_STATE_MODAL;
    XChangeProperty(atoms, window("dialog"), atoms._NET_WM_STATE, XA_ATOM, 32,
                    PropModeReplace,
                    reinterpret_cast<const unsigned char*>(&state), 1);
    EXPECT_EQ(wait(0).reason, "the dialog was made modal");
}

TEST_F(DialogTest, what_a_manager_does_not_support_cannot_be_checked)
{
    {
        const EwmhStandIn manager({"_NET_CLIENT_LIST_STACKING"});
        EXPECT_EQ(run("dialog open").outcome, Outcome::Unsupported);
    }
    const EwmhStandIn manager({"_NET_WM_STATE_MODAL"});
    EXPECT_EQ(run("dialog open other").outcome, Outcome::Manual);
}

TEST_F(DialogTest, a_dialog_that_is_closed_while_it_is_checked_fails)
{
    const EwmhStandIn manager({"_NET_CLIENT_LIST_STACKING"});
    start("dialog open");
    start("dialog close");
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(wait(1).outcome, Outcome::Fail);
}

TEST_F(DialogTest, the_window_manager_can_close_it)
{
    run("dialog open");
    XEvent close = make_event(ClientMessage);
    close.xany.display = tiny::get_display(); // XFilterEvent() reads it
    close.xclient.window = window("dialog");
    close.xclient.format = 32;
    close.xclient.data.l[0] = static_cast<long>(
            XInternAtom(tiny::get_display(), "WM_DELETE_WINDOW", False));
    loop.dispatch(close);
    until_event();
    EXPECT_EQ(window("dialog"), None);
    EXPECT_EQ(events, std::vector<std::string>{closed_dialog});
}

TEST_F(DialogTest, escape_closes_it_and_other_keys_do_not)
{
    run("dialog open");
    XEvent other = key_event(window("dialog"), XK_a);
    loop.dispatch(other);
    EXPECT_TRUE(dialogs.find("dialog")->is_running());
    XEvent escape = key_event(window("dialog"), XK_Escape);
    loop.dispatch(escape);
    until_event();
    EXPECT_EQ(events, std::vector<std::string>{closed_dialog});
}

TEST_F(DialogTest, its_button_closes_it_and_it_follows_its_size)
{
    run("dialog open");
    const ::Window made = window("dialog");
    ::Window root = None;
    ::Window above = None;
    ::Window* children = nullptr;
    unsigned int count = 0;
    ASSERT_NE(XQueryTree(tiny::get_display(), made, &root, &above, &children,
                         &count),
              0);
    ASSERT_EQ(count, 2u); // the text and the button
    const ::Window text = children[0];
    const ::Window button = children[1];
    XFree(children);

    XEvent resized = make_event(ConfigureNotify);
    resized.xany.display = tiny::get_display();
    resized.xconfigure.window = made;
    resized.xany.window = made;
    resized.xconfigure.width = 500;
    resized.xconfigure.height = 300;
    loop.dispatch(resized);
    XWindowAttributes where = {};
    XGetWindowAttributes(tiny::get_display(), button, &where);
    EXPECT_EQ(where.x, 200);
    XGetWindowAttributes(tiny::get_display(), text, &where);
    EXPECT_EQ(where.width, 476); // the whole width but the margins

    dialogs.restyle();
    send(button, make_event(EnterNotify));
    send(button, make_event(ButtonRelease));
    until_event();
    EXPECT_EQ(window("dialog"), None);
}
