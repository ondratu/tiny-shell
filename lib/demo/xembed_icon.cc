#include "demo/xembed_icon.h"

#include <X11/Xatom.h>
#include <X11/Xutil.h>

#include <algorithm>
#include <cstdint>
#include <utility>

#include "container.h"
#include "demo/eventually.h"
#include "demo/x_props.h"
#include "display.h"
#include "object.h"
#include "x_util.h"

namespace tiny::demo {

namespace {

constexpr long request_dock = 0;    //!< `SYSTEM_TRAY_REQUEST_DOCK`
constexpr long embedded_notify = 0; //!< `XEMBED_EMBEDDED_NOTIFY`
constexpr unsigned long xembed_mapped = 1;
constexpr int menu_width = 160;
constexpr int menu_line = 28;
constexpr int menu_entries = 3;

//! The visual that the tray asks for, else the one of the screen
XVisualInfo visual_of(const tiny::Display& display, ::Window owner)
{
    ::Display* x = display;
    const int screen = DefaultScreen(x);
    const Atom property = XInternAtom(x, "_NET_SYSTEM_TRAY_VISUAL", False);
    const auto asked = get_longs(x, owner, property, XA_VISUALID);

    XVisualInfo wanted = {};
    wanted.screen = screen;
    wanted.visualid = asked.empty()
                              ? XVisualIDFromVisual(DefaultVisual(x, screen))
                              : asked.front();
    int count = 0;
    XVisualInfo* list =
            XGetVisualInfo(x, VisualScreenMask | VisualIDMask, &wanted, &count);
    XVisualInfo rv = {};
    rv.visual = DefaultVisual(x, screen);
    rv.depth = DefaultDepth(x, screen);
    if (list != nullptr) {
        if (count > 0) {
            rv = *list;
        }
        XFree(list);
    }
    return rv;
}

} // namespace

//! The window of the icon with what belongs to it
struct XEmbedIcon::Icon {
    Icon() = default;
    ~Icon()
    {
        ::Display* x = tiny::get_display();
        // the tray may have destroyed the window with its own
        const XErrorTrap trap(x);
        if (gc != nullptr) {
            XFreeGC(x, gc);
        }
        if (window != None) {
            XDestroyWindow(x, window);
        }
        if (colormap != None) {
            XFreeColormap(x, colormap);
        }
    }

    Icon(const Icon&) = delete;
    Icon& operator=(const Icon&) = delete;

    //! The menu; the buttons go before the popover that they are in
    struct Menu {
        tiny::Popover box{menu_width, menu_entries* menu_line};
        std::vector<std::pair<int, std::unique_ptr<tiny::LabelButton>>> entries;
    };

    ::Window window = None;
    Colormap colormap = None; //!< of a visual that is not the one of the screen
    GC gc = nullptr;
    bool in_tray = false;  //!< its parent is not the root
    bool embedded = false; //!< `XEMBED_EMBEDDED_NOTIFY` came
    std::unique_ptr<Menu> menu;
    tiny::EventConnections events;
};

XEmbedIcon::XEmbedIcon(tiny::Timers& timers_arg, Emit emit_arg):
    timers(timers_arg), emit(std::move(emit_arg))
{}

XEmbedIcon::~XEmbedIcon()
{
    timers.cancel(cleanup);
}

Json XEmbedIcon::about() const
{
    return Json::object().set("kind", "xembed");
}

::Window XEmbedIcon::get_window() const
{
    return icon ? icon->window : None;
}

const tiny::LabelButton* XEmbedIcon::menu_button(int entry) const
{
    if (!icon || !icon->menu) {
        return nullptr;
    }
    for (const auto& one : icon->menu->entries) {
        if (one.first == entry) {
            return one.second.get();
        }
    }
    return nullptr;
}

void XEmbedIcon::make(::Window owner)
{
    const tiny::Display& display = tiny::get_display();
    ::Display* x = display;
    const int screen = DefaultScreen(x);
    const ::Window root = RootWindow(x, screen);
    const XVisualInfo visual = visual_of(display, owner);

    icon = std::make_unique<Icon>();
    XSetWindowAttributes attributes = {};
    unsigned long mask = CWBorderPixel;
    Colormap colors = DefaultColormap(x, screen);
    if (visual.visual != DefaultVisual(x, screen)) {
        icon->colormap = XCreateColormap(x, root, visual.visual, AllocNone);
        colors = icon->colormap;
        attributes.colormap = colors;
        mask |= CWColormap;
    }
    if (visual.depth == DefaultDepth(x, screen)) {
        attributes.background_pixmap = ParentRelative;
        mask |= CWBackPixmap;
    } else {
        // transparent with an alpha channel, and a depth that is not that of
        // the parent allows no ParentRelative
        attributes.background_pixel = 0;
        mask |= CWBackPixel;
    }
    icon->window = XCreateWindow(x, root, 0, 0, size, size, 0, visual.depth,
                                 InputOutput, visual.visual, mask, &attributes);

    const unsigned long info[] = {0, xembed_mapped}; // version, flags
    XChangeProperty(x, icon->window, display._XEMBED_INFO, display._XEMBED_INFO,
                    32, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(info), 2);
    const std::string title = "Tiny Demo";
    XChangeProperty(x, icon->window, display._NET_WM_NAME, display.UTF8_STRING,
                    8, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(title.data()),
                    static_cast<int>(title.size()));
    XClassHint names = {};
    std::string instance = "tiny-demo";
    std::string group = "TinyDemo";
    names.res_name = instance.data();
    names.res_class = group.data();
    XSetClassHint(x, icon->window, &names);

    XColor orange = {};
    orange.red = 0xffff;
    orange.green = 0x7878;
    icon->gc = XCreateGC(x, icon->window, 0, nullptr);
    if (visual.depth == 32) {
        XSetForeground(x, icon->gc, tray_picture(size)[size / 2]);
    } else if (XAllocColor(x, colors, &orange) != 0) {
        XSetForeground(x, icon->gc, orange.pixel);
    }
    listen();
}

void XEmbedIcon::listen()
{
    const tiny::Display& display = tiny::get_display();
    const ::Window window = icon->window;
    XSelectInput(display, window,
                 ExposureMask | ButtonPressMask | StructureNotifyMask);
    icon->events.connect(Expose, window, [this](const XEvent& e) {
        if (e.xexpose.count == 0) {
            draw();
        }
    });
    icon->events.connect(ConfigureNotify, window, [window](const XEvent&) {
        // the tray gives it its size, and may destroy it before this is read
        const XErrorTrap trap(tiny::get_display());
        XClearArea(tiny::get_display(), window, 0, 0, 0, 0, True);
    });
    icon->events.connect(ButtonPress, window,
                         [this](const XEvent& e) { pressed(e.xbutton); });
    icon->events.connect(ClientMessage, window, [this](const XEvent& e) {
        if (e.xclient.message_type == tiny::get_display()._XEMBED &&
            e.xclient.data.l[1] == embedded_notify) {
            icon->embedded = true;
        }
    });
    icon->events.connect(ReparentNotify, window, [this](const XEvent& e) {
        const bool in =
                e.xreparent.parent !=
                DefaultRootWindow(static_cast<::Display*>(tiny::get_display()));
        const bool given_back = !in && icon->in_tray;
        icon->in_tray = in;
        if (given_back) {
            lose("the tray");
        }
    });
    icon->events.connect(DestroyNotify, window, [this](const XEvent&) {
        icon->window = None;
        lose("the tray");
    });
}

void XEmbedIcon::add(const Done& done)
{
    if (busy) {
        done(Result::fail("the command before still waits", about()));
        return;
    }
    if (shown) {
        done(Result::fail("the icon is there already", about()));
        return;
    }
    const tiny::Display& display = tiny::get_display();
    ::Display* x = display;
    const std::string selection =
            "_NET_SYSTEM_TRAY_S" + std::to_string(DefaultScreen(x));
    const ::Window owner =
            XGetSelectionOwner(x, XInternAtom(x, selection.c_str(), False));
    if (owner == None) {
        done(Result::unsupported(
                "there is no system tray: nobody owns " + selection, about()));
        return;
    }
    make(owner);

    XEvent request = {};
    request.xclient.type = ClientMessage;
    request.xclient.window = owner;
    request.xclient.message_type = display._NET_SYSTEM_TRAY_OPCODE;
    request.xclient.format = 32;
    request.xclient.data.l[0] = CurrentTime;
    request.xclient.data.l[1] = request_dock;
    request.xclient.data.l[2] = static_cast<long>(icon->window);
    {
        const XErrorTrap trap(x); // the tray may be gone meanwhile
        XSendEvent(x, owner, False, NoEventMask, &request);
        if (trap.failed()) {
            withdraw();
            done(Result::fail("the tray is gone", about()));
            return;
        }
    }
    busy = true;
    lost.clear();
    eventually(
            timers,
            [this] {
                return !lost.empty() || (icon->in_tray && icon->embedded);
            },
            [this, owner, done](bool) { settle(owner, done); }, patience);
}

void XEmbedIcon::settle(::Window owner, const Done& done)
{
    busy = false;
    std::string wrong;
    if (!lost.empty()) {
        wrong = "the icon went while it was added: " + lost;
    } else if (!icon->in_tray) {
        wrong = "the tray did not take the window";
    } else if (!icon->embedded) {
        wrong = "the tray took the window but sent no XEMBED_EMBEDDED_NOTIFY";
    }
    if (!wrong.empty()) {
        withdraw();
        done(Result::fail(wrong, about()));
        return;
    }
    shown = true;
    done(Result::ok(
            about().set("window", static_cast<unsigned long>(icon->window))
                    .set("tray", static_cast<unsigned long>(owner))));
}

void XEmbedIcon::remove(const Done& done)
{
    if (busy) {
        done(Result::fail("the command before still waits", about()));
        return;
    }
    if (!shown) {
        done(Result::fail("there is no icon", about()));
        return;
    }
    withdraw();
    done(Result::ok(about()));
}

void XEmbedIcon::withdraw()
{
    shown = false;
    if (icon) {
        retired.push_back(std::move(icon));
        if (retired.back()->menu) {
            retired.back()->menu->box.unmap();
        }
        // nothing of it is heard any more
        for (const int type : {Expose, ConfigureNotify, ButtonPress,
                               ClientMessage, ReparentNotify, DestroyNotify}) {
            retired.back()->events.disconnect(static_cast<uint16_t>(type),
                                              retired.back()->window);
        }
        timers.cancel(cleanup);
        cleanup = timers.after(std::chrono::milliseconds(0),
                               [this] { retired.clear(); });
    }
}

void XEmbedIcon::lose(const std::string& by)
{
    if (!shown) {
        lost = by;
        return;
    }
    withdraw();
    emit("tray.removed", about().set("by", by));
}

void XEmbedIcon::draw()
{
    ::Display* x = tiny::get_display();
    const XErrorTrap trap(x); // the tray may destroy it at any time
    XWindowAttributes now = {};
    if (XGetWindowAttributes(x, icon->window, &now) == 0) {
        return;
    }
    const int side = std::min(now.width, now.height);
    const std::vector<uint32_t> picture = tray_picture(side);
    std::vector<XPoint> points;
    const int left = (now.width - side) / 2;
    const int top = (now.height - side) / 2;
    for (size_t i = 0; i < picture.size(); ++i) {
        if (picture[i] != 0) {
            const int at = static_cast<int>(i);
            points.push_back(tiny::x_point(left + at % side, top + at / side));
        }
    }
    XDrawPoints(x, icon->window, icon->gc, points.data(),
                static_cast<int>(points.size()), CoordModeOrigin);
}

void XEmbedIcon::pressed(const XButtonEvent& e)
{
    // a tray may show the icon while `add` still waits
    if (e.button == Button3) {
        open_menu(e.x_root, e.y_root);
    } else if (e.button == Button1 || e.button == Button2) {
        emit("tray.activated",
             about().set("how", e.button == Button1 ? "activate" : "secondary")
                     .set("x", e.x_root)
                     .set("y", e.y_root));
    }
}

void XEmbedIcon::open_menu(int x, int y)
{
    ::Display* display = tiny::get_display();
    const int screen = DefaultScreen(display);
    icon->menu = std::make_unique<Icon::Menu>();
    Icon::Menu& made = *icon->menu;
    made.box.realize(RootWindow(display, screen), 0, 0);
    for (const int entry :
         {TrayMenu::say_hello, TrayMenu::checked, TrayMenu::remove}) {
        std::string label = TrayMenu::label(entry);
        if (entry == TrayMenu::checked && menu.is_checked) {
            label.insert(0, "✓ ");
        }
        auto button = std::make_unique<tiny::LabelButton>(menu_width, menu_line,
                                                          label);
        button->on_click.connect(
                [this, entry](const XEvent&) { chosen(entry); });
        made.box.push_start(button.get());
        made.entries.emplace_back(entry, std::move(button));
    }
    // on the screen, above the click when there is no room below: trays are
    // at its edges
    const int border = 2 * made.box.get_border();
    const int half = made.box.get_width() / 2;
    const int high = made.box.get_height() + border;
    const int most = DisplayWidth(display, screen) - half - border;
    made.box.popup(std::clamp(x, half, std::max(half, most)),
                   y + high > DisplayHeight(display, screen)
                           ? std::max(0, y - high)
                           : y);
}

void XEmbedIcon::chosen(int entry)
{
    // a click that was on its way when the icon went
    if (!icon || !icon->menu) {
        return;
    }
    icon->menu->box.unmap(); // not destroyed: this is its button
    Json data = about().set("item", TrayMenu::label(entry));
    if (entry == TrayMenu::checked) {
        menu.is_checked = !menu.is_checked;
        data.set("checked", menu.is_checked);
    }
    emit("tray.menu", data);
    if (entry == TrayMenu::remove) {
        lose("the menu");
    }
}

} // namespace tiny::demo
