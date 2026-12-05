#include "demo/wm_info.h"

#include <X11/Xatom.h>
#ifdef TINY_RANDR
#include <X11/extensions/Xrandr.h>
#endif

#include <algorithm>
#include <cstdlib>

#include "demo/x_props.h"

namespace tiny::demo {

namespace {

Json rectangle(int x, int y, int width, int height)
{
    return Json::object()
            .set("x", x)
            .set("y", y)
            .set("width", width)
            .set("height", height);
}

Json monitors(::Display* display, int screen)
{
    Json rv = Json::array();
#ifdef TINY_RANDR
    int count = 0;
    int event = 0;
    int error = 0;
    int major = 0;
    int minor = 0;
    // an older server answers the request for monitors with an error, which
    // ends the program
    const bool listed = XRRQueryExtension(display, &event, &error) != False &&
                        XRRQueryVersion(display, &major, &minor) != 0 &&
                        (major > 1 || (major == 1 && minor >= 5));
    XRRMonitorInfo* list =
            listed ? XRRGetMonitors(display, RootWindow(display, screen), True,
                                    &count)
                   : nullptr;
    for (int i = 0; list != nullptr && i < count; ++i) {
        Json one =
                rectangle(list[i].x, list[i].y, list[i].width, list[i].height);
        one.set("name", atom_name(display, list[i].name));
        one.set("primary", list[i].primary != 0);
        rv.push(std::move(one));
    }
    if (list != nullptr) {
        XRRFreeMonitors(list);
    }
#else
    static_cast<void>(display);
    static_cast<void>(screen);
#endif
    return rv;
}

Result wm_info(const tiny::Display& display)
{
    ::Display* x = display;
    const int screen = DefaultScreen(x);
    const ::Window root = RootWindow(x, screen);
    const WmInfo wm = read_wm_info(display);

    int opcode = 0;
    int event = 0;
    int error = 0;
    const bool xwayland =
            XQueryExtension(x, "XWAYLAND", &opcode, &event, &error) != False;

    Json data = Json::object();
    data.set("name", wm.name);
    data.set("session", session_info(getenv("XDG_SESSION_TYPE"),
                                     getenv("XDG_CURRENT_DESKTOP"),
                                     getenv("WAYLAND_DISPLAY"), xwayland));
    // asked, not DisplayWidth(): that keeps the size of the time of the
    // connection
    XWindowAttributes whole = {};
    XGetWindowAttributes(x, root, &whole);
    data.set("screen", rectangle(0, 0, whole.width, whole.height));
    data.set("monitors", monitors(x, screen));

    const auto cardinal = [x, root](Atom property) {
        return get_longs(x, root, property, XA_CARDINAL);
    };
    const auto desktops = cardinal(display._NET_NUMBER_OF_DESKTOPS);
    if (!desktops.empty()) {
        data.set("desktops", desktops.front());
    }
    const auto current = cardinal(display._NET_CURRENT_DESKTOP);
    if (!current.empty()) {
        data.set("current_desktop", current.front());
    }
    // four numbers for every desktop, the one in use is told
    const auto areas = cardinal(display._NET_WORKAREA);
    const unsigned long desktop = current.empty() ? 0 : current.front();
    // compared before it is multiplied: the property may hold anything
    if (desktop < areas.size() / 4) {
        const size_t first = desktop * 4;
        const auto at = [&areas, first](size_t i) {
            return static_cast<int>(areas[first + i]);
        };
        data.set("work_area", rectangle(at(0), at(1), at(2), at(3)));
    }
    data.set("supported", Json::strings(wm.supported));

    if (wm.check == None) {
        return Result::unsupported("no window manager that follows EWMH "
                                   "(_NET_SUPPORTING_WM_CHECK)",
                                   std::move(data));
    }
    return Result::ok(std::move(data));
}

} // namespace

bool WmInfo::supports(const std::string& atom) const
{
    return std::find(supported.begin(), supported.end(), atom) !=
           supported.end();
}

WmInfo read_wm_info(const tiny::Display& display)
{
    ::Display* x = display;
    const ::Window root = DefaultRootWindow(x);
    WmInfo rv;
    const auto named =
            get_longs(x, root, display._NET_SUPPORTING_WM_CHECK, XA_WINDOW);
    if (named.empty()) {
        return rv;
    }
    const auto own = get_longs(x, named.front(),
                               display._NET_SUPPORTING_WM_CHECK, XA_WINDOW);
    if (own.empty() || own.front() != named.front()) {
        return rv;
    }
    rv.check = named.front();
    rv.name = get_text(x, rv.check, display._NET_WM_NAME, display.UTF8_STRING);
    for (const unsigned long atom :
         get_longs(x, root, display._NET_SUPPORTED, XA_ATOM)) {
        rv.supported.push_back(atom_name(x, atom));
    }
    return rv;
}

Json session_info(const char* session_type, const char* desktop,
                  const char* wayland_display, bool xwayland)
{
    const auto value = [](const char* text) {
        return std::string(text == nullptr ? "" : text);
    };
    return Json::object()
            .set("type", value(session_type))
            .set("desktop", value(desktop))
            .set("wayland_display", value(wayland_display))
            // an Xwayland older than 23.1 does not say what it is
            .set("xwayland", xwayland);
}

void add_wm_commands(Registry& registry)
{
    registry.add({"wm info",
                  "The window manager, what it supports, the desktops, the "
                  "monitors and the session",
                  {},
                  [](const Args&, const Done& done) {
                      done(wm_info(tiny::get_display()));
                  }});
}

} // namespace tiny::demo
