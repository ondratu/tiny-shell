#include "helpers.h"

#include <X11/Xatom.h>

#include "demo/x_props.h"

using namespace tiny::demo;

namespace {

class XPropsTest : public ::testing::Test {
  protected:
    XPropsTest():
        display(tiny::get_display()),
        window(XCreateSimpleWindow(display, root_window(), 0, 0, 1, 1, 0, 0, 0))
    {}
    ~XPropsTest() override
    {
        if (window != None) {
            XDestroyWindow(display, window);
        }
    }

    ::Display* display;
    ::Window window;
};

} // namespace

TEST_F(XPropsTest, numbers_and_texts_are_read)
{
    const long numbers[] = {1, 2, 70000};
    const Atom property = XInternAtom(display, "DEMO_TEST", False);
    XChangeProperty(display, window, property, XA_CARDINAL, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(numbers), 3);
    EXPECT_EQ(get_longs(display, window, property, XA_CARDINAL),
              (std::vector<unsigned long>{1, 2, 70000}));
    EXPECT_TRUE(get_longs(display, window, property, XA_ATOM).empty());
    EXPECT_EQ(get_text(display, window, property, XA_CARDINAL), "");

    const unsigned char text[] = "hello";
    XChangeProperty(display, window, property, XA_STRING, 8, PropModeReplace,
                    text, 5);
    EXPECT_EQ(get_text(display, window, property, XA_STRING), "hello");
    EXPECT_TRUE(get_longs(display, window, property, XA_STRING).empty());
}

TEST_F(XPropsTest, an_empty_property_gives_nothing)
{
    const Atom property = XInternAtom(display, "DEMO_EMPTY", False);
    XChangeProperty(display, window, property, XA_CARDINAL, 32, PropModeReplace,
                    nullptr, 0);
    EXPECT_TRUE(get_longs(display, window, property, XA_CARDINAL).empty());
}

TEST_F(XPropsTest, a_window_that_is_gone_gives_nothing)
{
    XDestroyWindow(display, window);
    EXPECT_TRUE(get_longs(display, window, XA_WM_HINTS, XA_CARDINAL).empty());
    window = None;
}

TEST_F(XPropsTest, atoms_have_names)
{
    EXPECT_EQ(atom_name(display, XA_CARDINAL), "CARDINAL");
    EXPECT_EQ(atom_name(display, None), "");
    EXPECT_EQ(atom_name(display, 0x1FFFFFF0), "");
}

TEST_F(XPropsTest, the_trap_tells_whether_there_was_an_error)
{
    const XErrorTrap trap(display);
    EXPECT_FALSE(trap.failed());
    XMapWindow(display, 0x1FFFFFF0);
    EXPECT_TRUE(trap.failed());
}
