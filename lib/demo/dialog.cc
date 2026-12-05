#include "demo/dialog.h"

#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include <algorithm>
#include <utility>
#include <vector>

#include "demo/eventually.h"
#include "demo/x_props.h"
#include "theme.h"

namespace tiny::demo {

namespace {

constexpr int start_width = 320;
constexpr int start_height = 120;
constexpr int margin = 12;
constexpr int line = 32;
constexpr int button_width = 100;

//! What can be seen of a dialog now
struct Seen {
    bool listed = false; //!< in `_NET_CLIENT_LIST_STACKING`, with its parent
    bool above = false;  //!< of its parent
    bool modal = false;  //!< `_NET_WM_STATE` has the modal state
    bool focused = false;
};

Seen look(const tiny::Display& display, ::Window window, ::Window parent)
{
    ::Display* x = display;
    const ::Window root = DefaultRootWindow(x);
    Seen rv;
    const auto stack =
            get_longs(x, root, display._NET_CLIENT_LIST_STACKING, XA_WINDOW);
    const auto own = std::find(stack.begin(), stack.end(), window);
    const auto base = parent == None
                              ? stack.begin()
                              : std::find(stack.begin(), stack.end(), parent);
    rv.listed = own != stack.end() && base != stack.end();
    rv.above = rv.listed && (parent == None || base < own);
    const auto states = get_longs(x, window, display._NET_WM_STATE, XA_ATOM);
    rv.modal = std::find(states.begin(), states.end(),
                         display._NET_WM_STATE_MODAL) != states.end();
    const auto active =
            get_longs(x, root, display._NET_ACTIVE_WINDOW, XA_WINDOW);
    rv.focused = !active.empty() && active.front() == window;
    return rv;
}

} // namespace

DialogWindow::DialogWindow(tiny::Display& display_arg, ::Window parent,
                           bool modal_arg, std::function<void()> closer):
    DemoWindow(display_arg),
    modal(modal_arg),
    text(start_width - 2 * margin, line,
         modal_arg ? "A modal dialog" : "A dialog that is not modal"),
    button(button_width, line, "Close")
{
    create({modal ? "Tiny Demo: modal dialog" : "Tiny Demo: dialog",
            "tiny-demo", "TinyDemo", start_width, start_height, start_width,
            start_height, 0, false});
    if (parent != None) {
        XSetTransientForHint(display, window, parent);
    }
    const Atom type = atoms._NET_WM_WINDOW_TYPE_DIALOG;
    XChangeProperty(display, window, atoms._NET_WM_WINDOW_TYPE, XA_ATOM, 32,
                    PropModeReplace,
                    reinterpret_cast<const unsigned char*>(&type), 1);
    if (modal) {
        // before the window is mapped: later it has to be asked for
        const Atom state = atoms._NET_WM_STATE_MODAL;
        XChangeProperty(display, window, atoms._NET_WM_STATE, XA_ATOM, 32,
                        PropModeReplace,
                        reinterpret_cast<const unsigned char*>(&state), 1);
    }
    text.set_align(tiny::Label::Align::Center);
    text.realize(window, margin, margin);
    text.map();
    button.realize(window, (start_width - button_width) / 2,
                   start_height - margin - line);
    button.on_click.connect(
            [closer = std::move(closer)](const XEvent&) { closer(); });
    button.map();
}

void DialogWindow::restyle()
{
    text.restyle();
    button.restyle();
    DemoWindow::restyle();
}

void DialogWindow::on_resize(int w, int h)
{
    text.resize(std::max(1, w - 2 * margin), line);
    XMoveWindow(display, button.get_window(), (w - button_width) / 2,
                h - margin - line);
}

void DialogWindow::on_key(XKeyEvent& e)
{
    KeySym symbol = NoSymbol;
    lookup(e, symbol);
    if (symbol == XK_Escape) {
        quit();
    } else {
        DemoWindow::on_key(e);
    }
}

Dialogs::Dialogs(Loop& loop_arg, Emit emit_arg):
    loop(loop_arg), emit(std::move(emit_arg))
{}

Dialogs::~Dialogs()
{
    while (!open_ones.empty()) {
        erase(open_ones.begin()->first);
    }
}

const DialogWindow* Dialogs::find(const std::string& name) const
{
    const auto it = open_ones.find(name);
    return it == open_ones.end() ? nullptr : it->second.get();
}

void Dialogs::restyle()
{
    for (const auto& one : open_ones) {
        one.second->restyle();
    }
}

bool Dialogs::is_open(const std::string& name, ::Window window) const
{
    const DialogWindow* found = find(name);
    return found != nullptr && found->get_window() == window;
}

void Dialogs::erase(const std::string& name)
{
    const auto it = open_ones.find(name);
    if (it == open_ones.end()) {
        return;
    }
    loop.remove(*it->second);
    open_ones.erase(it);
}

void Dialogs::dismissed(const std::string& name, ::Window window)
{
    // later: it is called by the window or by its button, which are destroyed
    loop.get_timers().after(std::chrono::milliseconds(0), [this, name, window] {
        if (is_open(name, window)) {
            erase(name);
            emit("dialog.closed", Json::object().set("name", name));
        }
    });
}

void Dialogs::open(const Args& args, const Done& done)
{
    const std::string name = args.get("name", "dialog");
    if (open_ones.count(name) != 0) {
        done(Result::fail("a dialog of this name is open"));
        return;
    }
    const bool modal = args.flag("modal", true).value_or(true);
    tiny::Display& display = tiny::get_display();
    // the button needs the window, which is there only after it is made
    auto id = std::make_shared<::Window>(None);
    auto made = std::make_unique<DialogWindow>(
            display, parent, modal, [this, name, id] { dismissed(name, *id); });
    const ::Window window = made->get_window();
    *id = window;
    loop.add(*made, [this, name, window] { dismissed(name, window); });
    made->show();
    open_ones[name] = std::move(made);

    const WmInfo wm = read_wm_info(display);
    const auto settled = [this, name, window, modal] {
        if (!is_open(name, window)) {
            return true;
        }
        const Seen seen = look(tiny::get_display(), window, parent);
        return seen.listed && seen.above && seen.modal == modal;
    };
    const auto report = [this, name, window, done](bool) {
        done(judge(name, window));
    };
    // without a window manager nobody is going to do anything
    eventually(loop.get_timers(), settled, report,
               wm.check == None ? std::chrono::milliseconds(0) : patience);
}

Result Dialogs::judge(const std::string& name, ::Window window) const
{
    if (!is_open(name, window)) {
        return Result::fail("the dialog was closed before it could be checked");
    }
    const tiny::Display& display = tiny::get_display();
    const WmInfo wm = read_wm_info(display);
    const bool modal = find(name)->is_modal();
    const Seen seen = look(display, window, parent);
    const Json data = Json::object()
                              .set("name", name)
                              .set("window", static_cast<unsigned long>(window))
                              .set("modal", modal)
                              .set("focused", seen.focused);
    if (wm.check == None) {
        return Result::unsupported("no window manager that follows EWMH", data);
    }
    if (modal && !wm.supports("_NET_WM_STATE_MODAL")) {
        return Result::unsupported(
                "the window manager does not support _NET_WM_STATE_MODAL",
                data);
    }
    if (modal != seen.modal) {
        return Result::fail(modal ? "the modal state is gone"
                                  : "the dialog was made modal",
                            data);
    }
    if (!wm.supports("_NET_CLIENT_LIST_STACKING")) {
        return Result::manual("see that the dialog is above its parent", data);
    }
    if (!seen.listed) {
        return Result::fail("the dialog or its parent is not in "
                            "_NET_CLIENT_LIST_STACKING",
                            data);
    }
    if (!seen.above) {
        return Result::fail("the dialog is below its parent", data);
    }
    return Result::ok(data);
}

void Dialogs::close(const Args& args, const Done& done)
{
    const std::string name = args.get("name", "dialog");
    if (open_ones.count(name) == 0) {
        done(Result::fail("no dialog of this name is open"));
        return;
    }
    erase(name);
    done(Result::ok(Json::object().set("name", name)));
}

void Dialogs::add_commands(Registry& registry)
{
    registry.add(
            {"dialog open",
             "Open a dialog of the main window and check what the window "
             "manager does with it",
             {{"name", "to tell the dialogs apart (dialog)", false, true},
              {"modal", "1 (default) or 0", false, false}},
             [this](const Args& args, const Done& done) { open(args, done); },
             [](const Args& args) {
                 return args.flag("modal", true) ? "" : "modal is 0 or 1";
             }});
    registry.add({"dialog close",
                  "Close a dialog",
                  {{"name", "of the dialog (dialog)", false, true}},
                  [this](const Args& args, const Done& done) {
                      close(args, done);
                  }});
}

} // namespace tiny::demo
