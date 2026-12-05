#include "helpers.h"

#include <X11/Xatom.h>

#include "demo/wm_info.h"

using namespace tiny::demo;

namespace {

void set_longs(::Window window, Atom property, Atom type,
               const std::vector<long>& values)
{
    XChangeProperty(tiny::get_display(), window, property, type, 32,
                    PropModeReplace,
                    reinterpret_cast<const unsigned char*>(values.data()),
                    static_cast<int>(values.size()));
}

//! The properties that a window manager of EWMH writes, written by hand
class Properties {
  public:
    Properties():
        atoms(tiny::get_display()),
        check(XCreateSimpleWindow(atoms, root_window(), 0, 0, 1, 1, 0, 0, 0))
    {
        const auto id = static_cast<long>(check);
        set_longs(root_window(), atoms._NET_SUPPORTING_WM_CHECK, XA_WINDOW,
                  {id});
        set_longs(check, atoms._NET_SUPPORTING_WM_CHECK, XA_WINDOW, {id});
        XChangeProperty(atoms, check, atoms._NET_WM_NAME, atoms.UTF8_STRING, 8,
                        PropModeReplace,
                        reinterpret_cast<const unsigned char*>("Paper"), 5);
        set_longs(root_window(), atoms._NET_SUPPORTED, XA_ATOM,
                  {static_cast<long>(atoms._NET_WM_STATE_MODAL)});
        set_longs(root_window(), atoms._NET_NUMBER_OF_DESKTOPS, XA_CARDINAL,
                  {2});
        set_longs(root_window(), atoms._NET_CURRENT_DESKTOP, XA_CARDINAL, {1});
        set_longs(root_window(), atoms._NET_WORKAREA, XA_CARDINAL,
                  {0, 0, 10, 10, 1, 2, 30, 40});
    }

    ~Properties()
    {
        for (const Atom property :
             {atoms._NET_SUPPORTING_WM_CHECK, atoms._NET_SUPPORTED,
              atoms._NET_NUMBER_OF_DESKTOPS, atoms._NET_CURRENT_DESKTOP,
              atoms._NET_WORKAREA}) {
            XDeleteProperty(atoms, root_window(), property);
        }
        if (check != None) {
            XDestroyWindow(atoms, check);
        }
    }

    tiny::Display& atoms;
    ::Window check;
};

Result run_wm_info()
{
    Registry registry;
    add_wm_commands(registry);
    Result rv = Result::fail("no result");
    registry.run("wm info", [&rv](const Result& result) { rv = result; });
    return rv;
}

} // namespace

TEST(WmInfoTest, without_a_window_manager_it_is_not_supported)
{
    EXPECT_EQ(read_wm_info(tiny::get_display()).check, None);
    const Result result = run_wm_info();
    EXPECT_EQ(result.outcome, Outcome::Unsupported);
    EXPECT_NE(result.data.dump().find("\"screen\""), std::string::npos);
}

TEST(WmInfoTest, the_window_manager_of_ewmh_is_read)
{
    const Properties manager;
    const WmInfo info = read_wm_info(tiny::get_display());
    EXPECT_EQ(info.check, manager.check);
    EXPECT_EQ(info.name, "Paper");
    EXPECT_TRUE(info.supports("_NET_WM_STATE_MODAL"));
    EXPECT_FALSE(info.supports("_NET_WM_STATE_ABOVE"));

    const Result result = run_wm_info();
    EXPECT_EQ(result.outcome, Outcome::Ok);
    const std::string data = result.data.dump();
    for (const char* part :
         {R"("name":"Paper")", R"("desktops":2)", R"("current_desktop":1)",
          R"("work_area":{"x":1,"y":2,"width":30,"height":40})",
          R"("supported":["_NET_WM_STATE_MODAL"])"}) {
        EXPECT_NE(data.find(part), std::string::npos) << part << " " << data;
    }
}

TEST(WmInfoTest, a_desktop_that_is_none_gives_no_work_area)
{
    const Properties manager;
    set_longs(root_window(), manager.atoms._NET_CURRENT_DESKTOP, XA_CARDINAL,
              {-1});
    const Result result = run_wm_info();
    EXPECT_EQ(result.outcome, Outcome::Ok);
    EXPECT_EQ(result.data.dump().find("work_area"), std::string::npos);
}

TEST(WmInfoTest, what_a_manager_left_behind_is_not_believed)
{
    Properties manager;
    XDestroyWindow(manager.atoms, manager.check);
    manager.check = None;
    EXPECT_EQ(read_wm_info(tiny::get_display()).check, None);
}

TEST(WmInfoTest, the_session_is_told_from_the_environment)
{
    EXPECT_EQ(session_info("wayland", "GNOME", "wayland-0", true).dump(),
              R"({"type":"wayland","desktop":"GNOME",)"
              R"("wayland_display":"wayland-0","xwayland":true})");
    EXPECT_EQ(session_info(nullptr, nullptr, nullptr, false).dump(),
              R"({"type":"","desktop":"","wayland_display":"",)"
              R"("xwayland":false})");
}
