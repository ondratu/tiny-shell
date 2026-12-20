#include <algorithm>
#include <cstdlib>
#include <chrono>
#include <cerrno>
#include <cstdint>
#include <csignal>
#include <cstring>
#include <iterator>
#include <set>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>

#include <X11/cursorfont.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>

#include "wm/shell_theme.h"
#include "object.h"
#include "spawn.h"
#include "wm/manager.h"
#include "wm/shell_state.h"
#include "wm/options.h"
#include "wm/process.h"
#include "wm/session_status.h"
#include "wm/system_info.h"
#include "wm/client.h"
#include "x_util.h"

namespace tiny {
extern Handlers handlers;
extern std::shared_ptr<Display> display;
} // namespace tiny

namespace {

//! The self-pipe: a signal handler may only write to it, the loop reads it
int quit_pipe[2] = {-1, -1};

//! The byte in the pipe is the number of the signal
void on_quit_signal(int number)
{
    const int saved_errno = errno;
    const char byte = static_cast<char>(number);
    if (write(quit_pipe[1], &byte, 1) < 0) {
        // the pipe is full, so the loop is going to wake up anyway
    }
    errno = saved_errno;
}

const int quit_signals[] = {SIGTERM, SIGHUP, SIGINT};

//! What the signals did before, to give it back (nohup ignores SIGHUP)
struct sigaction old_actions[sizeof(quit_signals) / sizeof(int)];

} // namespace

namespace tiny::wm {

Manager::Manager(::Display* display_arg, ::Window root_arg):

    display(display_arg),
    root(root_arg),

    running(true)
{
    tiny::reap_children();
    catch_quit_signals();
    // the programs of the shell get their own id, never the one it was given
    unsetenv("DESKTOP_STARTUP_ID");
    XSetWindowBackground(display_arg, root_arg, shell_theme.root_background);
    XSync(display_arg, True);

    arrow_cursor = XCreateFontCursor(display_arg, XC_left_ptr);
    XDefineCursor(display_arg, root_arg, arrow_cursor);

    ::Window rv_root;
    ::Window rv_parent;
    ::Window* rv_child;
    uint32_t rv_ccount;

    // Realized (but not mapped, so they are not taken as client windows)
    // before the existing windows are added to the dock.
    XWindowAttributes attrs;
    XGetWindowAttributes(display_arg, root_arg, &attrs);
    screen_width = attrs.width;
    screen_height = attrs.height;
    randr_base = select_monitor_events(display_arg, root_arg);
    monitors = read_monitors(display_arg, root_arg);
    choice = choose_monitors(monitors, primary_spec, secondary_spec);
    const tiny::Rect primary = monitors[choice.primary].area;

    wm_panel.set_icons(&wm_icons);
    wm_panel.realize(root_arg, primary.x, primary.y);
    wm_panel.place(primary);
    wm_panel.set_events();
    publish_panel_strut();

    wm_dock.set_icons(&wm_icons);
    wm_dock.set_screen(primary);
    wm_dock.realize(root_arg, wm_dock.area().x, wm_dock.area().y);
    wm_dock.set_events(EnterWindowMask | LeaveWindowMask);
    // the strip at the bottom of the screen that shows a hidden dock
    wm_dock_reveal.realize(root_arg, primary.x,
                           primary.y + primary.height -
                                   shell_theme.dock_reveal);
    wm_dock_reveal.resize(primary.width, shell_theme.dock_reveal);
    wm_dock_reveal.set_events();
    // the dock shows after the pointer has rested at the edge a moment, and
    // hides after the pointer has been off it and off the edge a moment (the
    // strip stays under the shown dock: the pointer at the edge is not over
    // the dock)
    wm_dock_reveal.on_reach.connect([this](const XEvent&) {
        timers.cancel(dock_hide_timer);
        dock_hide_timer = 0;
        if (dock_revealed || dock_show_timer) {
            return;
        }
        dock_show_timer = timers.after(dock_show_delay, [this] {
            dock_show_timer = 0;
            dock_revealed = true;
            update_dock_visibility();
            restack_layers();
        });
    });
    wm_dock_reveal.on_leave.connect([this](const XEvent&) {
        timers.cancel(dock_show_timer);
        dock_show_timer = 0;
        if (dock_revealed && !dock_hide_timer) {
            arm_dock_hide();
        }
    });
    Object::connect_window(EnterNotify, wm_dock.get_window(),
                           [this](const XEvent&) {
                               timers.cancel(dock_hide_timer);
                               dock_hide_timer = 0;
                           });
    Object::connect_window(LeaveNotify, wm_dock.get_window(),
                           [this](const XEvent& e) {
                               // moving between the icons of the dock is not leaving it
                               // (the grab of a menu is not leaving it either)
                               if (e.xcrossing.detail != NotifyInferior &&
                                   e.xcrossing.mode != NotifyGrab &&
                                   e.xcrossing.mode != NotifyUngrab &&
                                   dock_revealed && !dock_hide_timer) {
                                   arm_dock_hide();
                               }
                           });

    // the pixel in the top left corner of the screen
    wm_hot_corner.realize(root_arg, primary.x, primary.y);
    wm_hot_corner.set_events();
    wm_hot_corner.on_reach.connect([this](const XEvent&) {
        if (!hot_corner_action.empty()) {
            actions.run(hot_corner_action);
        }
    });

    wm_run.realize(root_arg, 0, 0);
    wm_run.set_events();

    wm_switcher.set_icons(&wm_icons);
    wm_switcher.realize(root_arg);
    wm_switcher.app_name = [this](const Window& window) {
        return switcher_name(window);
    };
    wm_switcher.icon_of = [this](const Window& window, int size) {
        return switcher_icon(window, size);
    };

    wm_unresponsive.realize(root_arg);
    wm_unresponsive.on_wait.connect([this](const XEvent&) {
        if (asked) {
            asked->postpone_ask(Window::Clock::now());
        }
        close_unresponsive_dialog();
    });
    wm_unresponsive.on_quit.connect([this](const XEvent&) {
        Window* window = asked;
        close_unresponsive_dialog();
        if (window) {
            window->kill_client();
        }
    });

    wm_session.realize(root_arg);
    wm_session.on_proceed.connect(
            [this](const XEvent&) { session_proceed_or_finish(); });
    wm_session.on_cancel.connect([this](const XEvent&) { session_cancel(); });

    wm_launcher.set_icons(&wm_icons);
    wm_launcher.realize(root_arg, 0, 0);
    wm_window_menu.realize(root_arg);
    wm_window_menu.on_action = [this](Window& window, WindowMenuAction action) {
        run_window_menu_action(window, action);
    };
    wm_launcher.set_events();
    wm_launcher.begin_startup = [this](const xdg::Application& app) {
        return begin_startup(app);
    };
    wm_launcher.on_started = [this](const std::string& id) {
        start_feedback(id);
    };
    wm_launcher.cancel_startup = [this](const std::string& id) {
        startup.finish(id);
        update_busy_cursor();
    };
    wm_launcher.keep_above(&wm_panel);
    wm_launcher.keep_above(&wm_dock);

    wm_run.set_screen(primary);
    wm_session.set_screen(primary);
    wm_switcher.set_screen(primary);
    wm_launcher.set_screen(primary);
    update_work_area(); // before the first window is placed

    XGrabServer(display_arg); // lock the X server for new events
    XQueryTree(display_arg, root_arg, &rv_root, &rv_parent, &rv_child,
               &rv_ccount);
    if (rv_ccount) {
        rv_ccount -= 1;
        XWindowAttributes child_attrs;

        for (uint32_t i = 0; i <= rv_ccount; ++i) {
            XGetWindowAttributes(display_arg, rv_child[i], &child_attrs);
            if (child_attrs.map_state == IsUnmapped) {
                continue; // will be mapped later
            }
            if (child_attrs.override_redirect) {
                continue; // menu, special tools (idesk) and so on
            }

            manage(rv_child[i], child_attrs, false);
        }
        XFree(rv_child);
    }

    if (!wm_tops.empty()) {
        wm_tops.back()->set_focus(); // the topmost one
    }

    is_button_down = [this]() {
        ::Window pointer_root;
        ::Window child;
        int x;
        int y;
        unsigned int buttons = 0;
        XQueryPointer(display, root, &pointer_root, &child, &x, &y, &x, &y,
                      &buttons);
        return (buttons & (Button1Mask | Button2Mask | Button3Mask |
                           Button4Mask | Button5Mask)) != 0;
    };
    is_pointer_at_dock = [this]() {
        ::Window pointer_root;
        ::Window child;
        int x;
        int y;
        int unused;
        unsigned int buttons;
        if (!XQueryPointer(display, root, &pointer_root, &child, &x, &y,
                           &unused, &unused, &buttons)) {
            return false; // on another screen
        }
        // the dock and the strip under it, down to the edge of the screen
        const tiny::Rect dock = dock_area();
        const tiny::Rect& screen = monitors[choice.primary].area;
        return x >= dock.x && x < dock.x + dock.width && y >= dock.y &&
               y < screen.y + screen.height;
    };
    is_alt_down = [this]() {
        char keys[32];
        XQueryKeymap(display, keys);
        const auto down = [&](KeySym alt) {
            const KeyCode code = XKeysymToKeycode(display, alt);
            return code != 0 && (keys[code / 8] & (1 << (code % 8))) != 0;
        };
        return down(XK_Alt_L) || down(XK_Alt_R);
    };
    set_supported();
    publish_desktops();
    publish_showing_desktop();
    publish_clients();

    wm_panel.map_all();
    wm_dock.map_all();
    wm_dock_reveal.map();
    update_dock_visibility();

    wm_dock.on_launch = [this](const std::string& id) {
        wm_launcher.hide();
        wm_launcher.launch(id);
    };
    wm_dock.list_actions = [this](const std::string& id) {
        return wm_launcher.action_names(id);
    };
    wm_dock.on_action = [this](const std::string& id, size_t index) {
        wm_launcher.hide();
        wm_launcher.launch_action(id, index);
    };
    wm_dock.on_toggle_favorite = [this](const std::string& id) {
        toggle_favorite(id);
    };
    wm_dock.on_move_favorite = [this](const std::string& id, size_t place) {
        move_favorite(id, place);
    };
    // the same menu as the icon of the dock has, over the launcher
    wm_launcher.on_menu = [this](const std::string& id,
                                 const XButtonEvent& be) {
        wm_dock.popup_menu(id, be.x_root, be.y_root);
    };
    wm_launcher.add_nested(&wm_dock.get_menu());
    wm_launcher.add_nested(&wm_dock.get_windows_menu());
    wm_dock.on_menu_closed = [this] {
        wm_launcher.refocus();
        update_dock_visibility(); // a menu kept the dock shown
    };
    lock_guard = std::make_unique<LockGuard>(LockGuard::Hooks{
            [this]() -> pid_t { return tiny::spawn_command(lock_command); },
            [](pid_t pid, int* status) {
                return tiny::child_ended(pid, status);
            },
            [](const std::string& text) { tiny::error("%s", text.c_str()); }});
    register_actions();
    wm_dock.get_menu_button().on_click.connect(
            [this](const XEvent&) { actions.run("launcher"); });
    // an item hides the menu first, so the launcher opens over the desktop
    auto connect_item = [this](tiny::LabelButton& item, const char* action) {
        item.on_click.connect([this, action](const XEvent&) {
            wm_panel.menu_main.unmap();
            actions.run(action);
        });
    };
    ApplicationsMenu& apps_menu = wm_panel.menu_applications;
    apps_menu.list_applications =
            [this]() -> const std::vector<xdg::Application>& {
        return wm_launcher.applications();
    };
    apps_menu.list_favorites = [this] { return favorites; };
    apps_menu.named_icon = [this](const std::string& name) {
        const Launcher::Icon& icon =
                wm_launcher.named_icon(name, shell_theme.menu_icon);
        return ApplicationsMenu::Icon{icon.picture, icon.width, icon.height};
    };
    apps_menu.on_launch = [this](const std::string& id) {
        wm_launcher.hide();
        wm_launcher.launch(id);
    };
    MainMenu& menu = wm_panel.menu_main;
    menu.on_open = [this] {
        if (logind) {
            logind->refresh();
        }
    };
    connect_item(menu.about, "about");
    connect_item(menu.settings, "settings");
    connect_item(menu.applications, "applications");
    connect_item(menu.terminal, "terminal");
    connect_item(menu.force_quit, "force-quit");
    connect_item(menu.suspend, "suspend");
    connect_item(menu.hibernate, "hibernate");
    connect_item(menu.restart, "restart");
    connect_item(menu.shutdown, "shutdown");
    connect_item(menu.lock, "lock");
    connect_item(menu.logout, "logout");

    XClearWindow(display_arg, root_arg);
    set_events();
    XSetErrorHandler(&Manager::on_error);
    XUngrabServer(display_arg); // unlock the X server
}

Manager::~Manager()
{
    grab_shortcuts(false);
    close_switcher(false);
    stop_move_resize(false);
    release_windows();
    clear_published();
    release_quit_signals();
    XUndefineCursor(display, root);
    for (const Cursor cursor : {arrow_cursor, busy_cursor}) {
        if (cursor != None) {
            XFreeCursor(display, cursor);
        }
    }

    if (old_error_handler) {
        XSetErrorHandler(old_error_handler);
    }
    // the display belongs to the caller, only stop managing the root window
    XSelectInput(display, root, 0);
}

void Manager::register_actions()
{
    actions.add("about", [this] { run_program({about_command}); });
    actions.add("settings", [this] { run_program({settings_command}); });
    actions.add("terminal", [this] { run_program(terminal_program); });
    actions.add("force-quit", [this] { run_program({force_quit_program}); });
    actions.add("restart", [this] { end_session(SessionKind::Restart); });
    actions.add("shutdown", [this] { end_session(SessionKind::Shutdown); });
    actions.add("lock", [this] { lock_screen(); });
    actions.add("suspend",
                [this] { sleep_computer("Suspend", PowerAction::Suspend); });
    actions.add("hibernate", [this] {
        sleep_computer("Hibernate", PowerAction::Hibernate);
    });
    actions.add("logout", [this] { end_session(SessionKind::Logout); });
    actions.add("applications", [this] {
        if (!wm_launcher.is_open()) { // the item opens it, never closes it
            wm_launcher.popup();
        }
    });
    actions.add("notifications", [this] {
        if (notification_dialog && notification_dialog->get_maped()) {
            notification_dialog->unmap();
        } else {
            open_notification_dialog();
        }
    });
    actions.add("launcher", [this] { wm_launcher.toggle(); });
    actions.add("run-dialog", [this] { wm_run.popup(); });
    actions.add("next-window", [this] { activate_next_window(); });
    actions.add("prev-window", [this] { activate_prev_window(); });
    actions.add("window-menu", [this] { open_active_window_menu(); });
    actions.add("show-desktop", [this] { toggle_desktop(); });
    actions.add("theme-dark", [this] { set_variant(Variant::Dark); });
    actions.add("theme-light", [this] { set_variant(Variant::Light); });
    actions.add("theme-toggle", [this] {
        set_variant(tiny::theme.get_variant() == Variant::Dark ? Variant::Light
                                                               : Variant::Dark);
    });
}

void Manager::set_variant(Variant variant)
{
    shell_theme.set_variant(variant);
    if (wm_xsettings) { // the programs that run follow the theme
        wm_xsettings->set(xsettings_source(variant));
    }
    if (portal_settings) { // the applications of the new toolkits too
        portal_settings->set_variant(variant);
    }
    if (wallpaper_command.empty()) { // a picture does not change with the theme
        XSetWindowBackground(display, root, shell_theme.root_background);
        XClearWindow(display, root);
    } else if (wallpaper_follows_theme) {
        run_wallpaper();
    }
    restyle_widgets();
}

void Manager::set_looks(Look panel_look, Look dock_look, Look launcher_look)
{
    shell_theme.set_looks(panel_look, dock_look, launcher_look);
    restyle_widgets();
}

void Manager::set_dock_bar(DockBar bar)
{
    wm_dock.set_bar(bar);
}

void Manager::set_dock_click(DockClick click)
{
    wm_dock.set_click(click);
}

void Manager::set_dock_show_desktop(bool show)
{
    if (!show) {
        if (desktop_icon != 0) {
            wm_dock.remove_extra(desktop_icon);
            desktop_icon = 0;
        }
        return;
    }
    if (desktop_icon == 0) {
        desktop_icon = wm_dock.add_extra(
                desktop_look(), [this] { show_desktop(!showing_desktop); },
                nullptr);
    }
}

DockExtra Manager::desktop_look() const
{
    DockExtra look;
    look.icon = "user-desktop";
    look.title = "Show desktop";
    look.marked = showing_desktop; // a dot while the windows are hidden
    return look;
}

void Manager::restyle_widgets()
{
    wm_panel.restyle();
    wm_panel.menu_main.restyle();
    wm_panel.menu_applications.restyle();
    wm_dock.restyle();
    wm_dock.get_menu().restyle();
    wm_dock.get_windows_menu().restyle();
    wm_window_menu.get_menu().restyle();
    wm_launcher.restyle();
    wm_run.restyle();
    wm_unresponsive.restyle();
    wm_session.restyle();
    if (status_area) {
        status_area->restyle();
    }
    for (const auto& entry : wm_windows) {
        entry.second->restyle_frame();
    }
}

void Manager::set_events()
{
    // StructureNotify: the size of the screen (RandR) changes
    // PropertyChange: the messages of the startup notification are sent with it
    XSelectInput(display, root,
                 SubstructureNotifyMask | SubstructureRedirectMask |
                         StructureNotifyMask | PropertyChangeMask);

    grab_shortcuts(true);
}

void Manager::set_supported()
{
    const tiny::Display& dsp = tiny::get_display();

    // only what is really handled, applications trust this list
    const Atom supported[] = {dsp._NET_SUPPORTED,
                              dsp._NET_SUPPORTING_WM_CHECK,
                              dsp._NET_CLIENT_LIST,
                              dsp._NET_CLIENT_LIST_STACKING,
                              dsp._NET_ACTIVE_WINDOW,
                              dsp._NET_CLOSE_WINDOW,
                              dsp._NET_WM_PING,
                              dsp._NET_WM_SYNC_REQUEST,
                              dsp._NET_WM_SYNC_REQUEST_COUNTER,
                              dsp._NET_WM_MOVERESIZE,
                              dsp._GTK_SHOW_WINDOW_MENU,
                              dsp._NET_MOVERESIZE_WINDOW,
                              dsp._NET_RESTACK_WINDOW,
                              dsp._NET_WM_FULLSCREEN_MONITORS,
                              dsp._NET_NUMBER_OF_DESKTOPS,
                              dsp._NET_CURRENT_DESKTOP,
                              dsp._NET_DESKTOP_GEOMETRY,
                              dsp._NET_DESKTOP_VIEWPORT,
                              dsp._NET_SHOWING_DESKTOP,
                              dsp._NET_DESKTOP_NAMES,
                              dsp._NET_WM_DESKTOP,
                              dsp._NET_WM_ALLOWED_ACTIONS,
                              dsp._NET_WM_ACTION_MOVE,
                              dsp._NET_WM_ACTION_RESIZE,
                              dsp._NET_WM_ACTION_MINIMIZE,
                              dsp._NET_WM_ACTION_SHADE,
                              dsp._NET_WM_ACTION_STICK,
                              dsp._NET_WM_ACTION_MAXIMIZE_HORZ,
                              dsp._NET_WM_ACTION_MAXIMIZE_VERT,
                              dsp._NET_WM_ACTION_FULLSCREEN,
                              dsp._NET_WM_ACTION_CHANGE_DESKTOP,
                              dsp._NET_WM_ACTION_CLOSE,
                              dsp._NET_WM_ACTION_ABOVE,
                              dsp._NET_WM_ACTION_BELOW,
                              dsp._NET_WM_STATE_STICKY,
                              dsp._NET_WM_STATE_SKIP_PAGER,
                              dsp._NET_FRAME_EXTENTS,
                              dsp._NET_REQUEST_FRAME_EXTENTS,
                              dsp._NET_WORKAREA,
                              dsp._NET_WM_NAME,
                              dsp._NET_WM_WINDOW_TYPE,
                              dsp._NET_WM_STATE,
                              dsp._NET_WM_STATE_MAXIMIZED_VERT,
                              dsp._NET_WM_STATE_MAXIMIZED_HORZ,
                              dsp._NET_WM_STATE_FULLSCREEN,
                              dsp._NET_WM_STATE_HIDDEN,
                              dsp._NET_WM_STATE_FOCUSED,
                              dsp._NET_WM_STATE_SKIP_TASKBAR,
                              dsp._NET_WM_STATE_ABOVE,
                              dsp._NET_WM_STATE_BELOW,
                              dsp._NET_WM_STATE_DEMANDS_ATTENTION,
                              dsp._NET_WM_STATE_MODAL,
                              dsp._NET_WM_STRUT,
                              dsp._NET_WM_STRUT_PARTIAL};
    XChangeProperty(display, root, dsp._NET_SUPPORTED, XA_ATOM, 32,
                    PropModeReplace,
                    reinterpret_cast<const unsigned char*>(supported),
                    sizeof(supported) / sizeof(Atom));

    if (check_window == None) {
        check_window =
                XCreateSimpleWindow(display, root, -1, -1, 1, 1, 0, 0, 0);
    }
    static const char name[] = "tiny-shell";
    XChangeProperty(display, check_window, dsp._NET_WM_NAME, dsp.UTF8_STRING, 8,
                    PropModeReplace,
                    reinterpret_cast<const unsigned char*>(name),
                    sizeof(name) - 1);
    // who the window manager is, for `tiny-shell --reload` (and for a tool
    // that wants to signal it)
    const auto pid = static_cast<unsigned long>(getpid());
    XChangeProperty(display, check_window, dsp._NET_WM_PID, XA_CARDINAL, 32,
                    PropModeReplace,
                    reinterpret_cast<const unsigned char*>(&pid), 1);
    const std::string host = local_host_name();
    XChangeProperty(display, check_window, XA_WM_CLIENT_MACHINE, XA_STRING, 8,
                    PropModeReplace,
                    reinterpret_cast<const unsigned char*>(host.c_str()),
                    static_cast<int>(host.size()));
    for (const ::Window w : {root, check_window}) {
        XChangeProperty(display, w, dsp._NET_SUPPORTING_WM_CHECK, XA_WINDOW, 32,
                        PropModeReplace,
                        reinterpret_cast<const unsigned char*>(&check_window),
                        1);
    }
}

void Manager::publish_desktops()
{
    const tiny::Display& dsp = tiny::get_display();
    XWindowAttributes attrs;
    XGetWindowAttributes(display, root, &attrs);
    const long one = 1;
    const long first = 0;
    const long geometry[] = {attrs.width, attrs.height};
    const long viewport[] = {0, 0};
    const struct {
        Atom property;
        const long* values = nullptr;
        int count = 0;
    } properties[] = {{dsp._NET_NUMBER_OF_DESKTOPS, &one, 1},
                      {dsp._NET_CURRENT_DESKTOP, &first, 1},
                      {dsp._NET_DESKTOP_GEOMETRY, geometry, 2},
                      {dsp._NET_DESKTOP_VIEWPORT, viewport, 2}};
    for (const auto& p : properties) {
        XChangeProperty(
                display, root, p.property, XA_CARDINAL, 32, PropModeReplace,
                reinterpret_cast<const unsigned char*>(p.values), p.count);
    }
    // the names are UTF-8 strings, each ended by a zero byte
    static const char names[] = "Desktop";
    XChangeProperty(display, root, dsp._NET_DESKTOP_NAMES, dsp.UTF8_STRING, 8,
                    PropModeReplace,
                    reinterpret_cast<const unsigned char*>(names),
                    sizeof(names)); // with the zero
}

void Manager::publish_showing_desktop()
{
    const long value = showing_desktop ? 1 : 0;
    XChangeProperty(display, root, tiny::get_display()._NET_SHOWING_DESKTOP,
                    XA_CARDINAL, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(&value), 1);
    if (desktop_icon != 0) {
        wm_dock.set_extra(desktop_icon, desktop_look());
    }
}

void Manager::start_feedback(const std::string& app_id)
{
    wm_dock.start_feedback(app_id, Dock::Clock::now() + dock_starting_time);
    if (feedback_timer == 0) { // runs only while an application starts
        feedback_timer =
                timers.every(dock_blink_period, [this] { step_feedback(); });
    }
}

void Manager::step_feedback()
{
    if (!wm_dock.step_starting(Dock::Clock::now())) {
        timers.cancel(feedback_timer);
        feedback_timer = 0;
    }
}

void Manager::toggle_desktop()
{
    // the key and the corner are quick, so say what happened (a pager or a
    // click on a window shows it by itself)
    const bool show = !showing_desktop;
    const size_t count = show_desktop(show);
    OsdContent content;
    content.icon = show ? "window-minimize" : "window-restore";
    if (show) {
        content.text = count ? "Windows hidden" : "No windows to hide";
    } else {
        content.text = count ? "Windows restored" : "No windows to restore";
    }
    show_osd(content, Osd::default_time);
}

size_t Manager::show_desktop(bool show)
{
    if (show == showing_desktop) {
        return 0;
    }
    size_t count = 0;
    showing_desktop = show;
    if (show) {
        desktop_hidden.clear();
        for (const auto& entry : wm_windows) {
            // a dialog goes with its window, a window that may not be
            // minimized stays
            if (!entry.second->get_minimized() &&
                entry.second->is_minimizable()) {
                desktop_hidden.push_back(entry.first);
            }
        }
        count = desktop_hidden.size();
        for (const ::Window child : desktop_hidden) {
            wm_windows[child]->minimize();
        }
    } else {
        const std::vector<::Window> hidden = std::move(desktop_hidden);
        desktop_hidden.clear();
        for (const ::Window child : hidden) {
            const auto it = wm_windows.find(child);
            if (it != wm_windows.end() && it->second->get_minimized()) {
                it->second->restore();
                ++count;
            }
        }
    }
    publish_showing_desktop();
    return count;
}

void Manager::clear_published()
{
    const tiny::Display& dsp = tiny::get_display();
    for (const Atom property :
         {dsp._NET_SUPPORTED, dsp._NET_SUPPORTING_WM_CHECK,
          dsp._NET_CLIENT_LIST, dsp._NET_CLIENT_LIST_STACKING,
          dsp._NET_ACTIVE_WINDOW, dsp._NET_NUMBER_OF_DESKTOPS,
          dsp._NET_CURRENT_DESKTOP, dsp._NET_DESKTOP_GEOMETRY,
          dsp._NET_DESKTOP_VIEWPORT, dsp._NET_SHOWING_DESKTOP,
          dsp._NET_DESKTOP_NAMES}) {
        XDeleteProperty(display, root, property);
    }
    if (check_window != None) {
        XDestroyWindow(display, check_window);
        check_window = None;
    }
}

void Manager::publish_clients()
{
    const tiny::Display& dsp = tiny::get_display();

    std::vector<::Window> clients;
    clients.reserve(wm_tops.size());
    for (const Window* window : wm_tops) {
        clients.push_back(window->get_child());
    }
    XChangeProperty(display, root, dsp._NET_CLIENT_LIST, XA_WINDOW, 32,
                    PropModeReplace,
                    reinterpret_cast<const unsigned char*>(clients.data()),
                    static_cast<int>(clients.size()));

    publish_stacking();

    // a minimized window is not the active one for the others
    const ::Window current =
            active && !active->get_minimized() ? active->get_child() : None;
    XChangeProperty(display, root, dsp._NET_ACTIVE_WINDOW, XA_WINDOW, 32,
                    PropModeReplace,
                    reinterpret_cast<const unsigned char*>(&current), 1);
}

void Manager::publish_stacking()
{
    const tiny::Display& dsp = tiny::get_display();

    // the frames lie on the root in the stacking order, the lowest first
    ::Window root_return;
    ::Window parent_return;
    ::Window* children = nullptr;
    unsigned int count = 0;
    std::vector<::Window> clients;
    clients.reserve(wm_tops.size());
    if (XQueryTree(display, root, &root_return, &parent_return, &children,
                   &count)) {
        for (unsigned int i = 0; i < count; ++i) {
            for (const Window* window : wm_tops) {
                if (window->frame() == children[i]) {
                    clients.push_back(window->get_child());
                    break;
                }
            }
        }
    }
    if (children) {
        XFree(children);
    }
    XChangeProperty(display, root, dsp._NET_CLIENT_LIST_STACKING, XA_WINDOW, 32,
                    PropModeReplace,
                    reinterpret_cast<const unsigned char*>(clients.data()),
                    static_cast<int>(clients.size()));
}

void Manager::restack_layers()
{
    // desktop, below, normal, panels and docks, above, fullscreen: the layers
    // from the bottom; the last one raised is on top of the others
    for (Window* window : wm_tops) {
        if (window->is_below() && !window->get_minimized()) {
            for (Window* dialog : transients_of(window)) {
                dialog->lower(); // a dialog stays with its parent, over it
            }
            window->lower();
        }
    }
    for (const ::Window desktop : wm_desktops) { // under all the others
        XLowerWindow(display, desktop);
    }
    XRaiseWindow(display, wm_panel.get_window());
    XRaiseWindow(display, wm_dock.get_window());
    for (const auto& dock : wm_docks) {
        XRaiseWindow(display, dock.first);
    }
    // the focused window last, so it stays on top of the others in its layer
    const auto raise_if = [this](Window* window, bool layer) {
        if (layer && !window->get_minimized()) {
            window->raise();
            for (Window* dialog : transients_of(window)) {
                dialog->raise(); // a dialog stays over its parent
            }
        }
    };
    const auto raise_layer = [&](bool (*in_layer)(const Window*)) {
        for (Window* window : wm_tops) {
            if (window != active) {
                raise_if(window, in_layer(window));
            }
        }
        if (active) {
            raise_if(active, in_layer(active));
        }
    };
    raise_layer([](const Window* w) { return w->is_above(); });
    raise_layer([](const Window* w) { return w->is_fullscreen(); });
    if (dock_revealed) { // the pointer asked for it, also over a full screen
        XRaiseWindow(display, wm_dock.get_window());
    }
    for (const ::Window popup : wm_popups) {
        XRaiseWindow(display, popup);
    }
    XRaiseWindow(display, wm_run.get_window()); // hidden until it is needed
    XRaiseWindow(display, wm_launcher.get_window());
    if (asked) {
        wm_unresponsive.place_over(asked->frame()); // follows its window
    }
    // over everything, also over a maximized or full screen window, or the
    // pointer at the edge of the screen would not reach it
    raise_pointer_strips();
    monitor_labels.raise();
    wm_osd.raise();
    wm_toasts.raise();
}

void Manager::raise_pointer_strips()
{
    if (wm_dock_reveal.get_maped()) {
        XRaiseWindow(display, wm_dock_reveal.get_window());
    }
    if (wm_hot_corner.get_maped()) {
        XRaiseWindow(display, wm_hot_corner.get_window());
        wm_hot_corner.settle();
    }
}

void Manager::set_fullscreen_monitors(Window* window,
                                      const XClientMessageEvent& e)
{
    // data[0..3] are the monitors of the top, bottom, left and right edge
    size_t edges[4];
    for (size_t i = 0; i < 4; ++i) {
        edges[i] =
                e.data.l[i] < 0 ? SIZE_MAX : static_cast<size_t>(e.data.l[i]);
    }
    const auto area = span_screens(screens_of_server(display, monitors),
                                   edges[0], edges[1], edges[2], edges[3]);
    if (!area) {
        return; // a monitor that is not there
    }
    window->set_fullscreen_span(*area);
    XChangeProperty(display, window->get_child(),
                    tiny::get_display()._NET_WM_FULLSCREEN_MONITORS,
                    XA_CARDINAL, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(e.data.l), 4);
}

void Manager::restack_window(Window* window, const XClientMessageEvent& e)
{
    // data[1] is the sibling, data[2] says where the window goes to it
    const auto sibling = static_cast<::Window>(e.data.l[1]);
    const long detail = e.data.l[2];
    const auto other = wm_windows.find(sibling);
    if (other != wm_windows.end() && other->second != window) {
        if (detail == Above) {
            window->stack_over(other->second->frame());
        } else if (detail == Below) {
            window->stack_under(other->second->frame());
        } else {
            return; // TopIf, BottomIf and Opposite are not honored
        }
    } else if (sibling == None) {
        if (detail == Above) {
            window->raise();
        } else if (detail == Below) {
            window->lower();
        } else {
            return;
        }
    } else {
        return; // a sibling that is not a window of ours
    }
    restack_layers(); // the panel and the layers stay where they belong
    publish_stacking();
}

void Manager::request_frame_extents(::Window child)
{
    const tiny::Display& dsp = tiny::get_display();
    FrameExtents extents;
    unsigned long functions;
    unsigned long decorations;
    if (!Window::get_motif_hints(child, functions, decorations)) {
        extents = Client::default_frame_extents();
    } else if (decorations) {
        extents = Client::frame_extents_for(decorations);
    }
    const long values[] = {extents.left, extents.right, extents.top,
                           extents.bottom};
    XChangeProperty(display, child, dsp._NET_FRAME_EXTENTS, XA_CARDINAL, 32,
                    PropModeReplace,
                    reinterpret_cast<const unsigned char*>(values), 4);
}

bool Manager::on_root_message(const XClientMessageEvent& e)
{
    const tiny::Display& dsp = tiny::get_display();
    if (e.message_type == dsp._NET_REQUEST_FRAME_EXTENTS) {
        if (!wm_windows.count(e.window)) { // a managed window has them
            request_frame_extents(e.window);
        }
        return true;
    }
    if (e.message_type == dsp.WM_PROTOCOLS &&
        static_cast<Atom>(e.data.l[0]) == dsp._NET_WM_PING) {
        // the echo of a ping names the client in data[2] (EWMH)
        const auto it = wm_windows.find(static_cast<::Window>(e.data.l[2]));
        if (it != wm_windows.end()) {
            it->second->pong();
            if (asked == it->second) {
                close_unresponsive_dialog(); // it lives, no need to ask
            }
        }
        return true;
    }
    if (e.message_type == dsp._TINY_SHELL_MONITORS) {
        switch (e.data.l[0]) {
            case 1: { // while its window lives, `tiny-settings` shows them
                monitor_numbers_owner = static_cast<::Window>(e.data.l[1]);
                XSelectInput(display, monitor_numbers_owner,
                             StructureNotifyMask);
                show_monitor_numbers();
                break;
            }
            case 2:
                if (reload) { // the same as SIGHUP
                    reload();
                }
                break;
            default:
                monitor_numbers_owner = None;
                hide_monitor_numbers();
                break;
        }
        return true;
    }
    if (e.message_type == dsp._NET_MOVERESIZE_WINDOW ||
        e.message_type == dsp._NET_RESTACK_WINDOW) {
        const auto found = wm_windows.find(e.window);
        if (found == wm_windows.end()) {
            return true; // not ours to move
        }
        if (e.message_type == dsp._NET_MOVERESIZE_WINDOW) {
            found->second->move_resize_request(e);
        } else {
            restack_window(found->second, e);
        }
        return true;
    }
    if (e.message_type == dsp._NET_STARTUP_INFO_BEGIN ||
        e.message_type == dsp._NET_STARTUP_INFO) {
        if (e.format == 8) {
            startup.feed(e.window, e.data.b,
                         e.message_type == dsp._NET_STARTUP_INFO_BEGIN,
                         StartupNotification::Clock::now());
            update_busy_cursor();
        }
        return true;
    }
    if (e.message_type == dsp._NET_WM_FULLSCREEN_MONITORS) {
        const auto found = wm_windows.find(e.window);
        if (found != wm_windows.end()) {
            set_fullscreen_monitors(found->second, e);
        }
        return true;
    }
    if (e.message_type == dsp._NET_SHOWING_DESKTOP) {
        show_desktop(e.data.l[0] != 0);
        return true;
    }
    if (e.message_type == dsp._NET_CURRENT_DESKTOP ||
        e.message_type == dsp._NET_NUMBER_OF_DESKTOPS) {
        publish_desktops(); // there is one desktop, whatever is asked
        return true;
    }
    if (e.message_type == dsp._NET_WM_DESKTOP) {
        // only "all the desktops" or the one there is
        const auto found = wm_windows.find(e.window);
        const auto desktop =
                static_cast<unsigned long>(e.data.l[0]) & Window::all_desktops;
        if (found != wm_windows.end() &&
            (desktop == 0 || desktop == Window::all_desktops)) {
            found->second->set_sticky(desktop == Window::all_desktops);
        }
        return true;
    }
    if (e.message_type == dsp.WM_CHANGE_STATE) {
        // XIconifyWindow() of the client; it is only a request (ICCCM 4.1.4)
        const auto found = wm_windows.find(e.window);
        if (found != wm_windows.end() && e.data.l[0] == IconicState &&
            found->second->is_minimizable()) {
            found->second->minimize();
        }
        return true;
    }
    if (e.message_type != dsp._NET_ACTIVE_WINDOW &&
        e.message_type != dsp._NET_CLOSE_WINDOW) {
        return false; // the window knows the rest
    }
    const auto it = wm_windows.find(e.window);
    if (it == wm_windows.end()) {
        return true; // unknown window, nothing to do
    }
    if (e.message_type == dsp._NET_ACTIVE_WINDOW) {
        // data[0] is the source: 1 an application, 2 a pager (the user)
        const bool by_application = e.data.l[0] == 1;
        if (!by_application ||
            may_activate(it->second, static_cast<unsigned long>(e.data.l[1]))) {
            focus_window(it->second);
        } else {
            it->second->set_demands_attention(true); // the user decides
        }
    } else {
        it->second->close();
    }
    return true;
}

void Manager::catch_quit_signals()
{
    if (pipe(quit_pipe) != 0) {
        tiny::error("Can't create the pipe for signals, SIGTERM is not caught");
        quit_pipe[0] = quit_pipe[1] = -1;
        return;
    }
    for (const int fd : quit_pipe) {
        fcntl(fd, F_SETFD, FD_CLOEXEC);
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    }
    struct sigaction action = {};
    action.sa_handler = on_quit_signal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;
    for (size_t i = 0; i < sizeof(quit_signals) / sizeof(int); ++i) {
        sigaction(quit_signals[i], &action, &old_actions[i]);
    }
}

void Manager::release_quit_signals()
{
    for (size_t i = 0; i < sizeof(quit_signals) / sizeof(int); ++i) {
        sigaction(quit_signals[i], &old_actions[i], nullptr);
    }
    for (int& fd : quit_pipe) {
        if (fd >= 0) {
            close(fd);
            fd = -1;
        }
    }
}

int Manager::ping_timeout_ms() const
{
    const auto now = Window::Clock::now();
    int rv = -1;
    const auto soonest = [&](const Window::Clock::time_point at) {
        const auto left =
                std::chrono::ceil<std::chrono::milliseconds>(at - now);
        const int ms = static_cast<int>(std::max<long long>(left.count(), 0));
        rv = rv < 0 ? ms : std::min(rv, ms);
    };
    for (const auto& it : wm_windows) {
        if (const auto at = it.second->get_ping_wakeup()) {
            soonest(*at);
        }
        if (const auto at = it.second->get_ask_time(); at && !asked) {
            soonest(*at);
        }
    }
    return rv;
}

void Manager::set_power_commands(const std::string& restart,
                                 const std::string& shutdown)
{
    if (!restart.empty()) {
        restart_command = restart;
    }
    if (!shutdown.empty()) {
        shutdown_command = shutdown;
    }
}

void Manager::set_sleep_commands(std::string suspend, std::string hibernate)
{
    suspend_command = std::move(suspend);
    hibernate_command = std::move(hibernate);
    update_sleep_items();
}

void Manager::set_named_power_commands(std::set<PowerAction> named)
{
    named_commands = std::move(named);
    update_sleep_items();
}

void Manager::update_sleep_items()
{
    wm_panel.menu_main.set_sleep_items(can_do(PowerAction::Suspend),
                                       can_do(PowerAction::Hibernate));
}

bool Manager::logind_decides(PowerAction action) const
{
    if (!logind || named_commands.count(action) > 0) {
        return false;
    }
    const std::optional<bool> offered = logind->offers(action);
    // a restart that logind does not allow is left to the command, so the
    // item that is always there does something
    const bool optional_item =
            action == PowerAction::Suspend || action == PowerAction::Hibernate;
    return offered.has_value() && (optional_item || *offered);
}

const std::string& Manager::power_command(PowerAction action) const
{
    switch (action) {
        case PowerAction::Reboot:
            return restart_command;
        case PowerAction::PowerOff:
            return shutdown_command;
        case PowerAction::Suspend:
            return suspend_command;
        case PowerAction::Hibernate:
            break;
    }
    return hibernate_command;
}

bool Manager::can_do(PowerAction action) const
{
    if (logind_decides(action)) {
        return logind->offers(action).value_or(false);
    }
    return !power_command(action).empty();
}

void Manager::do_power(PowerAction action, const std::string& title)
{
    if (!logind_decides(action)) {
        run_power_command(title, power_command(action));
        return;
    }
    const std::string asked_of = std::string("logind ") + power_method(action);
    logind->perform(action, [this, title, asked_of](const std::string& reason) {
        tiny::error("%s: %s failed: %s", title.c_str(), asked_of.c_str(),
                    reason.c_str());
        wm_session.show_failure(title, asked_of, "failed: " + reason);
    });
}

void Manager::set_power_control(std::unique_ptr<PowerControl> control)
{
    logind = std::move(control);
    if (logind) {
        logind->on_changed = [this] { update_sleep_items(); };
        logind->on_sleep = [this](bool going) { on_prepare_for_sleep(going); };
        logind->on_lock = [this] { on_lock_request(); };
        logind->delay_sleep(lock_before_sleep);
    }
    update_sleep_items();
}

void Manager::set_lock_before_sleep(bool lock)
{
    lock_before_sleep = lock;
    if (logind) {
        logind->delay_sleep(lock);
    }
}

int Manager::next_timeout_ms() const
{
    int rv = ping_timeout_ms();
    const auto join = [&rv](int ms) {
        rv = (rv < 0 || ms < 0) ? std::max(rv, ms) : std::min(rv, ms);
    };
    join(timers.timeout_ms());
    if (const auto at = startup.next_deadline()) {
        const auto left = std::chrono::ceil<std::chrono::milliseconds>(
                *at - StartupNotification::Clock::now());
        join(static_cast<int>(std::max<long long>(left.count(), 0)));
    }
    return rv;
}

std::string Manager::make_startup_id()
{
    // the program, the pid and the time make it different from the ones of
    // other launchers; the time is the one of the last action of the user
    return "tiny-shell-" + std::to_string(getpid()) + "-" +
           std::to_string(++startup_serial) + "_TIME" +
           std::to_string(has_user_time ? last_user_time : 0);
}

std::string Manager::begin_startup(const xdg::Application& app)
{
    const std::string id = make_startup_id();
    StartupSequence sequence;
    sequence.id = id;
    sequence.name = app.entry.name;
    sequence.icon = app.entry.icon;
    sequence.wmclass = app.entry.startup_wm_class;
    startup.begin(std::move(sequence), StartupNotification::Clock::now());
    update_busy_cursor();
    return id;
}

void Manager::note_started(::Window child)
{
    if (startup.sequences().empty()) {
        return;
    }
    const tiny::Display& dsp = tiny::get_display();
    bool ended = false;
    Atom type;
    int format;
    unsigned long count;
    unsigned long left;
    unsigned char* data = nullptr;
    if (XGetWindowProperty(display, child, dsp._NET_STARTUP_ID, 0, 256, False,
                           AnyPropertyType, &type, &format, &count, &left,
                           &data) == Success &&
        data && format == 8 && count > 0) {
        ended = startup.finish(
                std::string(reinterpret_cast<const char*>(data), count));
    }
    if (data) {
        XFree(data);
    }
    XClassHint klass = {};
    if (!ended && XGetClassHint(display, child, &klass)) {
        ended = startup.finish_class(klass.res_name ? klass.res_name : "",
                                     klass.res_class ? klass.res_class : "");
        if (klass.res_name) {
            XFree(klass.res_name);
        }
        if (klass.res_class) {
            XFree(klass.res_class);
        }
    }
    if (ended) {
        update_busy_cursor();
    }
}

void Manager::check_startup()
{
    if (startup.expire(StartupNotification::Clock::now())) {
        update_busy_cursor();
    }
}

void Manager::refresh_cursors()
{
    XUndefineCursor(display, root);
    for (Cursor* cursor : {&arrow_cursor, &busy_cursor}) {
        if (*cursor != None) {
            XFreeCursor(display, *cursor);
            *cursor = None;
        }
    }
    arrow_cursor = XCreateFontCursor(display, XC_left_ptr);
    if (cursor_busy) {
        busy_cursor = XCreateFontCursor(display, XC_watch);
    }
    XDefineCursor(display, root, cursor_busy ? busy_cursor : arrow_cursor);
}

void Manager::update_busy_cursor()
{
    const bool busy = startup.busy();
    if (busy && busy_cursor == None) {
        busy_cursor = XCreateFontCursor(display, XC_watch);
    }
    if (busy == cursor_busy) {
        return;
    }
    cursor_busy = busy;
    XDefineCursor(display, root, busy ? busy_cursor : arrow_cursor);
}

void Manager::check_pings()
{
    const auto now = Window::Clock::now();
    for (const auto& it : wm_windows) {
        it.second->expire_ping(now);
        it.second->ping_if_due(now);
    }
    ask_next();
}

void Manager::ask_next()
{
    if (!session.idle()) {
        return; // the session ends: that dialog is the one that matters
    }
    if (asked) {
        return; // one question at a time, the others wait their turn
    }
    // The longest waiting first; each is checked again right before it is
    // shown, the situation may have changed since it was queued.
    const auto now = Window::Clock::now();
    for (;;) {
        Window* next = nullptr;
        Window::Clock::time_point next_at;
        for (const auto& it : wm_windows) {
            const auto at = it.second->get_ask_time();
            if (at && *at <= now && (!next || *at < next_at)) {
                next = it.second;
                next_at = *at;
            }
        }
        if (!next) {
            return;
        }
        if (next->client_process_gone()) {
            next->postpone_ask(now); // the connection is about to close
            continue;
        }
        ask_to_quit(next);
        return;
    }
}

void Manager::ask_to_quit(Window* window)
{
    asked = window;
    // the other windows of the process go away with it
    const pid_t pid = window->get_killable_pid();
    unsigned others = 0;
    for (const auto& it : wm_windows) {
        if (pid && it.second != window &&
            it.second->get_killable_pid() == pid) {
            ++others;
        }
    }
    wm_unresponsive.popup(window->get_wm_name(), others);
    wm_unresponsive.place_over(window->frame());
}

void Manager::close_unresponsive_dialog()
{
    asked = nullptr;
    wm_unresponsive.unmap();
}

bool Manager::wait_for_event()
{
    // A client that floods the queue must not delay the signal.
    for (bool wait = XPending(display) == 0;; wait = true) {
        std::vector<pollfd> fds = {{ConnectionNumber(display), POLLIN, 0},
                                   {quit_pipe[0], POLLIN, 0}};
        std::vector<tiny::FdWatch::Id> watched;
        watches.prepare(fds, watched);
        if (poll(fds.data(), tiny::poll_count(fds),
                 wait ? next_timeout_ms() : 0) < 0 &&
            errno != EINTR) {
            return false;
        }
        check_pings();
        check_startup();
        timers.run_due();
        watches.dispatch(fds, watched, 2);
        if (!running) {
            return false; // a timer or a watch asked to end the loop
        }
        if (fds[1].revents & POLLIN) {
            char drain[16];
            bool quit = false;
            bool hangup = false;
            for (ssize_t n;
                 (n = read(quit_pipe[0], drain, sizeof(drain))) > 0;) {
                for (ssize_t i = 0; i < n; ++i) {
                    (drain[i] == SIGHUP ? hangup : quit) = true;
                }
            }
            // SIGHUP reads the configuration again, but only when something
            // can do it: it still ends a shell that has no configuration
            if (hangup && !reload) {
                quit = true;
            }
            if (quit) {
                return false;
            }
            if (hangup) {
                reload();
            }
        }
        if (XPending(display) > 0) {
            return true;
        }
    }
}

void Manager::main_loop()
{
    XEvent event;

    bool raise_labels = false; //!< the last event changed the stacking
    while (running) {
        reframe_windows();
        if (raise_labels) { // after the handler of that event
            raise_labels = false;
            monitor_labels.raise();
            raise_pointer_strips();
            wm_osd.raise();
            wm_toasts.raise();
        }
        if (!wait_for_event()) {
            running = false; // SIGTERM, SIGHUP or SIGINT
            break;
        }
        XNextEvent(display, &event);
        const ::Window window = tiny::window_of_event(event);

        if (event.type == ClientMessage && on_root_message(event.xclient)) {
            continue;
        }

        if (session_keyboard &&
            (event.type == KeyPress || event.type == KeyRelease)) {
            session_key(event.xkey); // the question has the keyboard
            continue;
        }

        if (dragged && drag_by_click) { // the window menu moves or resizes it
            if (event.type == KeyPress &&
                XLookupKeysym(&event.xkey, 0) == XK_Escape) {
                end_click_drag(true);
                continue;
            }
            if (event.type == ButtonPress && event.xbutton.button <= Button3) {
                end_click_drag(false);
                continue;
            }
            if (event.type == KeyPress || event.type == KeyRelease) {
                continue; // no switcher or menu while the pointer is held
            }
        }
        if (release_pending && event.type == ButtonRelease) {
            release_pending = false;
            XUngrabPointer(display, CurrentTime);
            continue;
        }
        if (dragged && event.type == MotionNotify) {
            while (XCheckTypedEvent(display, MotionNotify, &event)) {}
            if (check_anchor && !check_warp(event.xmotion)) {
                continue;
            }
            move_resize_to(event.xmotion.x_root, event.xmotion.y_root);
            continue;
        }
        if (dragged && event.type == ButtonRelease) {
            if (drag_by_click) {
                continue; // a click ends it, not the release of the one before
            }
            // the other buttons and the wheel do not end it
            if (!drag_button || event.xbutton.button == drag_button) {
                stop_move_resize();
            }
            continue;
        }

        // a window raised (a full screen one, a client that asks for it) must
        // not hide the strip that shows the dock
        if ((event.type == ConfigureNotify || event.type == MapNotify) &&
            window != wm_dock_reveal.get_window() &&
            window != wm_hot_corner.get_window()) {
            raise_pointer_strips();
        }

        // the numbers of the monitors and the on-screen display stay over the
        // window that was raised; only the change of another window counts, or
        // raising them (and the strip below) would be an endless chain of
        // events
        raise_labels = changes_stacking(event.type, window);

        auto signal_id = std::make_pair(event.type, window);

        // call manager handlers first
        if (tiny::handlers.count(signal_id)) {
            tiny::handlers.call_handler(signal_id, event);
            // the active window moved or got another size
            if (event.type == ConfigureNotify && active && !dragged &&
                window == active->frame()) {
                update_dock_visibility();
            }
            continue;
        }

        switch (event.type) {
            case MappingNotify: // another layout: other keys for shortcuts
                on_mapping_notify(event.xmapping);
                break;
            case KeyPress: // shortcuts
                on_key_press(event.xkey);
                break;
            case KeyRelease: // shortcuts
                on_key_release(event.xkey);
                break;
            case UnmapNotify: // need for delete windows frames (wm_windows)
                on_unmap_notify(event.xunmap);
                break;
            case SelectionClear: // another manager replaces us
                on_selection_clear(event.xselectionclear);
                break;
            case DestroyNotify: // the client is gone, also when minimized
                on_destroy_notify(event.xdestroywindow);
                break;
            case PropertyNotify: // the struts of a dock
                on_property_notify(event.xproperty);
                break;
            case MapRequest: // need to create windows frames for new windows
                on_map_request(event.xmaprequest);
                break;
            case ConfigureRequest: // need for resize requests from app windows
                on_configure_request(event.xconfigurerequest);
                break;
            case ConfigureNotify: // the screen has a new size
                on_root_configure(event.xconfigure);
                break;
            default:
                if (wm_keyboard && xkb && xkb->is_event(event)) {
                    wm_keyboard->set_groups(xkb->read());
                    break;
                }
                if (randr_base && is_monitor_event(event, *randr_base)) {
                    on_monitors_changed(event);
                    break;
                }
#ifdef DEBUG
                fprintf(stderr, "Unhandled event: %s (%lx)\n",
                        tiny::event_to_string(event), window);
#endif
                break;
        }
    }
    reframe_windows();
}

void Manager::start_move_resize(Window* window, const XClientMessageEvent& e)
{
    const long direction = e.data.l[2];
    if (direction == MOVE_RESIZE_CANCEL) {
        if (dragged == window) {
            stop_move_resize();
        }
        return;
    }
    const unsigned edges = edges_of_direction(direction);
    // the keyboard variants are left out
    if (direction != MOVE_BY_POINTER && !edges) {
        return;
    }
    if (!may_drag(*window, edges) || !is_button_down()) {
        return;
    }
    stop_move_resize();

    const Cursor cursor = XCreateFontCursor(
            display, edges ? tiny::Position::get_cursor_shape(
                                     static_cast<uint16_t>(edges))
                           : XC_fleur);
    const int grabbed = XGrabPointer(
            display, root, False, ButtonReleaseMask | PointerMotionMask,
            GrabModeAsync, GrabModeAsync, None, cursor, CurrentTime);
    XFreeCursor(display, cursor);
    if (grabbed != GrabSuccess) {
        return;
    }
    if (!is_button_down()) { // it was let go before the grab
        XUngrabPointer(display, CurrentTime);
        return;
    }
    dragged = window;
    drag_button = static_cast<unsigned>(e.data.l[3]);
    window->begin_drag(edges, static_cast<int>(e.data.l[0]),
                       static_cast<int>(e.data.l[1]));
}

void Manager::open_window_menu(Window* window, int x_root, int y_root)
{
    // not in the middle of a move or resize, which holds the pointer
    if (window->get_minimized() || dragged) {
        return;
    }
    wm_window_menu.popup(*window, x_root, y_root);
}

void Manager::open_active_window_menu()
{
    if (!active || active->get_minimized()) {
        return;
    }
    XWindowAttributes frame;
    if (!XGetWindowAttributes(display, active->frame(), &frame)) {
        return;
    }
    open_window_menu(active, frame.x, frame.y + active->frame_extents().top);
}

void Manager::run_window_menu_action(Window& window, WindowMenuAction action)
{
    using Action = WindowMenuAction;
    if (action != Action::Minimize && action != Action::Close) {
        window.set_focus(); // the menu had it
    }
    switch (action) {
        case Action::Restore:
            window.restore();
            break;
        case Action::Maximize:
            window.maximize();
            break;
        case Action::Minimize:
            window.minimize();
            break;
        case Action::Move:
            start_click_drag(&window, false);
            break;
        case Action::Resize:
            start_click_drag(&window, true);
            break;
        case Action::RollUp:
            window.shade(true);
            break;
        case Action::RollDown:
            window.shade(false);
            break;
        case Action::AlwaysOnTop:
            window.set_above(true);
            break;
        case Action::NotAlwaysOnTop:
            window.set_above(false);
            break;
        case Action::Close:
            window.close();
            break;
    }
}

bool Manager::may_drag(const Window& window, unsigned edges)
{
    return edges ? window.is_resizable() && !window.get_maximized() &&
                           !window.is_fullscreen() && !window.is_shaded()
                 : window.is_movable() && !window.is_fullscreen();
}

void Manager::start_click_drag(Window* window, bool resize)
{
    const unsigned edges =
            resize ? tiny::Position::Bottom | tiny::Position::Right : 0;
    // a maximized window is restored by its title bar, not by the menu
    if (!may_drag(*window, edges) || window->get_maximized()) {
        return;
    }
    stop_move_resize();

    const Cursor cursor = XCreateFontCursor(
            display, resize ? tiny::Position::get_cursor_shape(
                                      static_cast<uint16_t>(edges))
                            : XC_fleur);
    const int grabbed = XGrabPointer(
            display, root, False,
            ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
            GrabModeAsync, GrabModeAsync, None, cursor, CurrentTime);
    XFreeCursor(display, cursor);
    if (grabbed != GrabSuccess) {
        return;
    }
    // Escape puts the window back; the other keys go on as they did
    if (XGrabKeyboard(display, root, False, GrabModeAsync, GrabModeAsync,
                      CurrentTime) != GrabSuccess) {
        XUngrabPointer(display, CurrentTime);
        return;
    }

    // a move keeps the distance of the window from the pointer, a resize
    // takes the corner of the window to the pointer
    ::Window pointer_root;
    ::Window pointer_child;
    int x = 0;
    int y = 0;
    int unused;
    unsigned int buttons;
    XQueryPointer(display, root, &pointer_root, &pointer_child, &x, &y, &unused,
                  &unused, &buttons);
    if (resize) {
        XWindowAttributes frame;
        if (!XGetWindowAttributes(display, window->frame(), &frame)) {
            XUngrabKeyboard(display, CurrentTime);
            XUngrabPointer(display, CurrentTime);
            return; // the window is gone
        }
        x = frame.x + frame.width + frame.border_width;
        y = frame.y + frame.height + frame.border_width;
        // the pointer goes to the corner it drags
        XWarpPointer(display, None, root, 0, 0, 0, 0, x, y);
        // Motion from before the warp is still queued: it would shrink the
        // window to the old place of the pointer before it grows from the
        // corner.
        XSync(display, False);
        XEvent stale;
        while (XCheckTypedEvent(display, MotionNotify, &stale)) {}
    }
    dragged = window;
    drag_by_click = true;
    drag_button = 0;
    drag_start_x = x;
    drag_start_y = y;
    click_edges = edges;
    check_anchor = resize;
    window->begin_drag(edges, x, y);
}

bool Manager::check_warp(const XMotionEvent& motion)
{
    check_anchor = false;
    // A warp is only a request: Xephyr and a pointer that a virtual machine
    // sets from outside can leave the pointer where it was. The corner is
    // not under it then, so the drag goes on from the pointer, relative to
    // where it is, and the window does not jump to it.
    constexpr int tolerance = 16;
    if (std::abs(motion.x_root - drag_start_x) <= tolerance &&
        std::abs(motion.y_root - drag_start_y) <= tolerance) {
        return true;
    }
    drag_start_x = motion.x_root;
    drag_start_y = motion.y_root;
    dragged->begin_drag(click_edges, drag_start_x, drag_start_y);
    return false;
}

void Manager::end_click_drag(bool cancel)
{
    if (!dragged || !drag_by_click) {
        return;
    }
    if (cancel) { // back where it was
        dragged->drag_to(drag_start_x, drag_start_y);
        stop_move_resize();
        return;
    }
    // The click is over when its button is released; until then the pointer
    // stays grabbed, so the application under it does not see half a click.
    Window* window = dragged;
    dragged = nullptr;
    drag_by_click = false;
    release_pending = true;
    XUngrabKeyboard(display, CurrentTime);
    window->end_drag();
    update_dock_visibility();
}

void Manager::move_resize_to(int x_root, int y_root)
{
    if (dragged) {
        dragged->drag_to(x_root, y_root);
        update_dock_visibility();
    }
}

void Manager::stop_move_resize(bool finish)
{
    if (!dragged) {
        return;
    }
    Window* window = dragged;
    dragged = nullptr;
    if (drag_by_click) {
        drag_by_click = false;
        XUngrabKeyboard(display, CurrentTime);
    }
    release_pending = false;
    XUngrabPointer(display, CurrentTime);
    if (finish) {
        window->end_drag();
        update_dock_visibility(); // not in the destructor, `active` may be gone
    }
}

void Manager::focus_window(Window* window)
{
    show_desktop(false); // the user goes back to the windows
    if (window->get_minimized()) {
        window->restore();
    }
    // the windows a dialog belongs to lie under it, the oldest at the bottom
    std::vector<Window*> parents;
    const Window* from = window;
    while (parents.size() < wm_tops.size()) {
        parents.push_back(parent_of(from));
        if (!parents.back()) {
            parents.pop_back();
            break;
        }
        from = parents.back();
    }
    for (auto it = parents.rbegin(); it != parents.rend(); ++it) {
        (*it)->raise();
    }
    // a modal dialog gets the focus instead of the window it belongs to
    Window* target = window;
    for (size_t depth = 0; depth < wm_tops.size(); ++depth) {
        target->raise();
        const std::vector<Window*> dialogs = modal_dialogs_of(target);
        if (dialogs.empty()) {
            break;
        }
        target = dialogs.back();
    }
    target->set_focus(); // raises the window as well
    for (Window* dialog : transients_of(target)) {
        dialog->raise(); // a dialog that is not modal stays over its parent
    }
    if (asked) {
        wm_unresponsive.place_over(asked->frame());
    }
    // do not wait for FocusIn, the next Alt + Tab can come before it
    remember_active(target, XEvent());
}

bool Manager::is_listed(const Window* window) const
{
    // a minimized window needs its icon, it is the way back
    return !is_dialog(window) &&
           (!window->skip_taskbar() || window->get_minimized());
}

std::vector<Window*> Manager::recent_windows() const
{
    std::vector<Window*> found;
    std::copy_if(wm_recent.items().begin(), wm_recent.items().end(),
                 std::back_inserter(found),
                 [this](const Window* window) { return is_listed(window); });
    return found;
}

void Manager::activate_next_window()
{
    const std::vector<Window*> windows = recent_windows();
    if (windows.size() > 1) { // the one before the current window
        focus_window(windows[1]);
    } else if (windows.size() == 1 && windows[0]->get_minimized()) {
        focus_window(windows[0]); // the only way back
    }
}

void Manager::activate_prev_window()
{
    const std::vector<Window*> windows = recent_windows();
    if (windows.size() > 1) { // the one used the longest ago
        focus_window(windows.back());
    } else if (windows.size() == 1 && windows[0]->get_minimized()) {
        focus_window(windows[0]);
    }
}

Window* Manager::previous_shown(const Window* window) const
{
    for (Window* found : wm_recent.items()) {
        if (found != window && !found->get_minimized() &&
            parent_of(found) != window) {
            return found;
        }
    }
    return nullptr;
}

void Manager::set_application_icon(Window* window)
{
    if (window->get_wm_class().empty() &&
        window->get_wm_class_instance().empty()) {
        return;
    }
    const xdg::Application* app = wm_launcher.find_application(
            window->get_wm_class_instance(), window->get_wm_class());
    if (app == nullptr) {
        return;
    }
    window->set_app_id(app->id);
    const Launcher::Icon& icon = wm_launcher.application_icon(*app);
    if (icon.picture != None) {
        window->set_app_icon({icon.picture, icon.width, icon.height});
    }
}

void Manager::set_favorites(
        std::vector<std::string> ids,
        std::function<void(const std::vector<std::string>&)> changed)
{
    favorites = std::move(ids);
    favorites_changed = std::move(changed);
    update_favorites();
}

void Manager::update_favorites()
{
    std::vector<DockFavorite> shown;
    for (const std::string& id : favorites) {
        const xdg::Application* app = wm_launcher.find_application(id);
        if (app == nullptr) { // not installed (now), it stays in the list
            continue;
        }
        const Launcher::Icon& icon = wm_launcher.application_icon(*app);
        shown.push_back({id, {icon.picture, icon.width, icon.height}});
    }
    wm_dock.set_favorites(std::move(shown));
}

void Manager::toggle_favorite(const std::string& id)
{
    const auto it = std::find(favorites.begin(), favorites.end(), id);
    if (it == favorites.end()) {
        favorites.push_back(id);
    } else {
        favorites.erase(it);
    }
    update_favorites();
    if (favorites_changed) {
        favorites_changed(favorites);
    }
}

void Manager::move_favorite(const std::string& id, size_t place)
{
    // the favorites that are not installed are not in the dock, they keep their
    // places in the list
    std::vector<std::string> shown;
    for (const std::string& favorite : favorites) {
        if (wm_launcher.find_application(favorite) != nullptr) {
            shown.push_back(favorite);
        }
    }
    const auto it = std::find(shown.begin(), shown.end(), id);
    if (it == shown.end()) {
        return;
    }
    shown.erase(it);
    shown.insert(shown.begin() + static_cast<std::ptrdiff_t>(
                                         std::min(place, shown.size())),
                 id);
    auto next = shown.begin();
    for (std::string& favorite : favorites) {
        if (wm_launcher.find_application(favorite) != nullptr) {
            favorite = *next++;
        }
    }
    update_favorites();
    if (favorites_changed) {
        favorites_changed(favorites);
    }
}

void Manager::connect_window(Window* window)
{
    window->on_focus.connect(
            [this, window](const XEvent& e) { on_window_focus(window, e); });
    window->on_minimize.connect(
            [this, window](const XEvent&) { on_window_minimize(window); });
    window->on_unresponsive.connect([this](const XEvent&) { ask_next(); });
    window->on_modal.connect(
            [this, window](const XEvent&) { on_window_modal(window); });
    window->on_skip_taskbar.connect(
            [this, window](const XEvent&) { update_dock_entry(window); });
    window->on_layer.connect([this](const XEvent&) {
        restack_layers();
        publish_stacking();
    });
    window->on_attention.connect(
            [this, window](const XEvent& e) { wm_dock.redraw(window, e); });
    window->on_user_time.connect(
            [this, window](const XEvent&) { on_window_user_time(window); });
    window->on_reframe.connect(
            [this, window](const XEvent&) { on_window_reframe(window); });
    window->set_timers(&timers);
    window->on_move_resize_request.connect([this, window](const XEvent& e) {
        start_move_resize(window, e.xclient);
    });
    window->on_window_menu_request.connect([this, window](const XEvent& e) {
        open_window_menu(window, e.xbutton.x_root, e.xbutton.y_root);
    });
    window->on_modifier_drag.connect([this](const XEvent&) {
        super_down = false; // Super was used to move a window, not to open
    });
}

Window* Manager::parent_of(const Window* window) const
{
    const auto it = wm_windows.find(window->get_transient_for());
    return it == wm_windows.end() || it->second == window ? nullptr
                                                          : it->second;
}

bool Manager::is_dialog(const Window* window) const
{
    // a toolbar or a menu knows its place and has its own icon
    const Window::WMType type = window->get_wm_type();
    return parent_of(window) &&
           (type == Window::WMType::DIALOG || type == Window::WMType::NORMAL);
}

std::vector<Window*> Manager::transients_of(const Window* window) const
{
    std::vector<Window*> found;
    std::copy_if(wm_tops.begin(), wm_tops.end(), std::back_inserter(found),
                 [&](const Window* other) {
                     return other != window && is_dialog(other) &&
                            parent_of(other) == window;
                 });
    return found;
}

std::vector<Window*> Manager::modal_dialogs_of(const Window* window) const
{
    std::vector<Window*> found;
    const ::Window group = window->get_window_group();
    std::copy_if(wm_tops.begin(), wm_tops.end(), std::back_inserter(found),
                 [&](const Window* other) {
                     if (other == window || !other->is_modal()) {
                         return false;
                     }
                     if (parent_of(other)) { // modal for its parent only
                         return is_dialog(other) && parent_of(other) == window;
                     }
                     // no parent: modal for the whole group
                     return group != None &&
                            other->get_window_group() == group &&
                            !other->get_minimized();
                 });
    return found;
}

void Manager::center_over(Window* dialog, const Window* parent)
{
    XWindowAttributes outer;
    XWindowAttributes inner;
    if (!XGetWindowAttributes(display, parent->frame(), &outer) ||
        !XGetWindowAttributes(display, dialog->frame(), &inner)) {
        return;
    }
    // on the monitor of the parent
    const tiny::Rect area =
            areas_at({outer.x, outer.y, outer.width, outer.height}).work;
    const int x = std::min(outer.x + (outer.width - inner.width) / 2,
                           area.x + area.width - inner.width);
    const int y = std::min(outer.y + (outer.height - inner.height) / 2,
                           area.y + area.height - inner.height);
    dialog->move_to(std::max(x, area.x), std::max(y, area.y));
}

void Manager::on_window_focus(Window* window, const XEvent& e)
{
    if (modal_dialogs_of(window).empty()) {
        remember_active(window, e);
    } else {
        focus_window(window); // clicked on a window with a modal dialog
    }
}

void Manager::on_window_modal(const Window* dialog)
{
    if (!dialog->is_modal() || !active) {
        return;
    }
    const std::vector<Window*> blocking = modal_dialogs_of(active);
    if (std::find(blocking.begin(), blocking.end(), dialog) != blocking.end()) {
        focus_window(active); // the focus moves on to the dialog
    }
}

void Manager::update_dock_entry(Window* window)
{
    const bool wanted = is_listed(window);
    if (wanted && !wm_dock.contains(window)) {
        wm_dock.add(window);
    } else if (!wanted && wm_dock.contains(window)) {
        wm_dock.remove(window);
    }
}

void Manager::on_window_reframe(const Window* window)
{
    // the window is in the middle of its own handler, so do it later
    const ::Window child = window->get_child();
    if (std::find(reframes.begin(), reframes.end(), child) == reframes.end()) {
        reframes.push_back(child);
    }
}

void Manager::reframe_windows()
{
    const std::vector<::Window> children = std::move(reframes);
    reframes.clear();
    for (const ::Window child : children) {
        reframe(child);
    }
}

void Manager::reframe(::Window child)
{
    const tiny::Display& dsp = tiny::get_display();
    const auto it = wm_windows.find(child);
    if (it == wm_windows.end()) {
        return;
    }
    const bool was_minimized = it->second->get_minimized();
    const bool was_active = it->second == active && !was_minimized;

    // withdrawing a window forgets its state, the client keeps it
    std::vector<Atom> states;
    Atom type;
    int format;
    unsigned long count = 0;
    unsigned long left;
    unsigned char* data = nullptr;
    if (XGetWindowProperty(display, child, dsp._NET_WM_STATE, 0, 32, False,
                           XA_ATOM, &type, &format, &count, &left,
                           &data) == Success &&
        data && format == 32) {
        const auto* atoms = reinterpret_cast<const Atom*>(data);
        states.assign(atoms, atoms + count);
    }
    if (data) {
        XFree(data);
    }

    // the reparenting unmaps the client, which is not its own wish
    reframed = {child, NextRequest(display), 0};
    unmanage(child, true, true);
    XWindowAttributes attrs;
    if (XGetWindowAttributes(display, child, &attrs)) {
        if (!states.empty()) {
            XChangeProperty(
                    display, child, dsp._NET_WM_STATE, XA_ATOM, 32,
                    PropModeReplace,
                    reinterpret_cast<const unsigned char*>(states.data()),
                    static_cast<int>(states.size()));
        }
        Window* window = manage(child, attrs, false);
        XMapWindow(display, child);
        if (window && was_active) {
            focus_window(window);
        } else if (window && was_minimized) {
            window->minimize();
        }
    }
    XSync(display, False);
    reframed.last = NextRequest(display);
}

void Manager::remember_active(Window* window, const XEvent& e)
{
    if (active && active != window) {
        active->return_focus();
        wm_dock.redraw(active, e);
    }
    active = window;
    wm_recent.touch(window);
    // a dialog is used with the window it belongs to, which Alt + Tab lists
    const Window* from = window;
    for (size_t depth = 0; depth < wm_tops.size(); ++depth) {
        // the list holds non-const pointers
        // NOLINTNEXTLINE(misc-const-correctness)
        Window* parent = parent_of(from);
        if (!parent) {
            break;
        }
        wm_recent.touch(parent);
        from = parent;
    }
    note_user_time(window); // focused by the user, or at least with a time
    wm_dock.redraw(active, e);
    restack_layers();
    publish_clients();
    update_dock_visibility();
}

void Manager::on_window_minimize(Window* window)
{
    if (asked == window && window->get_minimized()) {
        close_unresponsive_dialog(); // nobody looks at it, ask later
    }
    update_dock_entry(window);
    if (window == active) {
        publish_clients();        // _NET_ACTIVE_WINDOW
        update_dock_visibility(); // a minimized window covers nothing
    }
    // a dialog has no dock icon, so it goes and comes back with its parent
    Window* parent = parent_of(window);
    if (parent && parent->get_minimized() != window->get_minimized()) {
        if (window->get_minimized()) {
            parent->minimize();
        } else {
            parent->restore();
        }
    }
    for (Window* dialog : transients_of(window)) {
        if (dialog->get_minimized() == window->get_minimized()) {
            continue;
        }
        if (window->get_minimized()) {
            dialog->minimize();
        } else {
            dialog->restore();
        }
    }
}

pid_t Manager::run_system_command(const std::string& command)
{
    if (command.empty()) {
        return -1;
    }
    const pid_t pid = tiny::spawn_command(command);
    if (pid < 0) {
        const int spawn_errno = errno; // the caller reads it too
        tiny::error("Can't run '%s': %s", command.c_str(), strerror(errno));
        errno = spawn_errno;
    }
    return pid;
}

void Manager::end_session(SessionKind kind)
{
    // without the command nothing would end the session, and the windows
    // would be closed for nothing
    const PowerAction action = kind == SessionKind::Restart
                                       ? PowerAction::Reboot
                                       : PowerAction::PowerOff;
    if (kind != SessionKind::Logout && !can_do(action)) {
        return;
    }
    if (kind != SessionKind::Logout && session.idle() &&
        !logind_decides(action)) {
        // a command that this user can't run: say it before the windows close
        const std::string& line = power_command(action);
        const std::string problem = command_problem(line);
        if (!problem.empty()) {
            wm_session.show_failure(kind, line, problem);
            return;
        }
    }
    sleep_request.cancel(); // the end of the session comes first
    timers.cancel(sleep_timer);
    sleep_timer = 0;
    if (!session.begin(kind)) {
        return; // it is ending already
    }
    close_unresponsive_dialog(); // the question of the session comes first
    if (!session_confirm) {
        session_proceed();
        return;
    }
    wm_session.show_question(kind, session.seconds_left());
    // Return and Escape; when something else holds the keyboard (a menu that
    // is just closing) the buttons still work
    session_keyboard = XGrabKeyboard(display, root, False, GrabModeAsync,
                                     GrabModeAsync, CurrentTime) == GrabSuccess;
    session_keys_from =
            SessionEnd::Clock::now() + std::chrono::milliseconds(300);
    session_timer = timers.every(std::chrono::milliseconds(250),
                                 [this] { session_tick(); });
}

void Manager::session_stop_timer()
{
    timers.cancel(session_timer);
    session_timer = 0;
}

void Manager::session_release_keyboard()
{
    if (session_keyboard) {
        XUngrabKeyboard(display, CurrentTime);
        session_keyboard = false;
    }
}

void Manager::session_proceed_or_finish()
{
    if (session.phase() == SessionEnd::Phase::Closing) {
        session_finish(); // "... Anyway": what is left is not waited for
    } else {
        session_proceed();
    }
}

void Manager::session_proceed()
{
    session_release_keyboard();
    session.proceed();
    for (const auto& it : wm_windows) {
        Window* window = it.second;
        if (session_counts(*window)) {
            window->ask_to_close(); // asked once: a dialog it opens is the user's
        }
    }
    if (session_timer == 0) {
        session_timer = timers.every(std::chrono::milliseconds(250),
                                     [this] { session_tick(); });
    }
    session_check_windows();
}

bool Manager::session_counts(const Window& window)
{
    switch (window.get_wm_type()) {
        case Window::WMType::DOCK:
        case Window::WMType::DESKTOP:
        case Window::WMType::POPUP:
            return false; // a bar, the desktop, a tooltip: not the work of the user
        default:
            return window.can_ask_to_close();
    }
}

std::vector<std::string> Manager::session_open_applications()
{
    std::set<std::string> names;
    for (const auto& it : wm_windows) {
        if (session_counts(*it.second)) {
            names.insert(switcher_name(*it.second));
        }
    }
    return {names.begin(), names.end()};
}

void Manager::session_check_windows()
{
    const std::vector<std::string> open = session_open_applications();
    if (open.empty()) {
        session_finish();
    } else {
        wm_session.show_waiting(session.kind(), open);
    }
}

void Manager::session_tick()
{
    const auto now = SessionEnd::Clock::now();
    switch (session.phase()) {
        case SessionEnd::Phase::Confirm:
            if (session.timed_out(now)) {
                session_proceed();
            } else {
                wm_session.show_question(session.kind(),
                                         session.seconds_left(now));
            }
            return;
        case SessionEnd::Phase::Closing:
            session_check_windows();
            return;
        case SessionEnd::Phase::Idle:
            break;
    }
    session_stop_timer();
}

void Manager::session_key(const XKeyEvent& e)
{
    if (e.type != KeyPress || SessionEnd::Clock::now() < session_keys_from) {
        return;
    }
    XKeyEvent copy = e;
    const KeySym key = XLookupKeysym(&copy, 0);
    if (key == XK_Escape) {
        session_cancel();
    } else if (key == XK_Return || key == XK_KP_Enter) {
        session_proceed();
    }
}

void Manager::session_cancel()
{
    session_stop_timer();
    session_release_keyboard();
    session.cancel();
    wm_session.unmap();
}

void Manager::session_finish()
{
    const SessionKind kind = session.kind();
    session_stop_timer();
    session_release_keyboard();
    session.cancel();
    wm_session.unmap();
    if (kind == SessionKind::Logout) {
        running = false;
        return;
    }
    do_power(kind == SessionKind::Restart ? PowerAction::Reboot
                                          : PowerAction::PowerOff,
             session_title(kind));
}

void Manager::run_power_command(const std::string& title,
                                const std::string& command)
{
    session_command_line = command;
    session_command_title = title;
    session_command_pid = run_system_command(session_command_line);
    session_command_at = SessionEnd::Clock::now();
    if (session_command_pid < 0) {
        wm_session.show_failure(title, session_command_line,
                                std::string("can't be started: ") +
                                        strerror(errno));
        return;
    }
    timers.cancel(session_watch_timer);
    session_watch_timer = timers.every(std::chrono::milliseconds(250),
                                       [this] { session_watch_command(); });
}

void Manager::session_watch_command()
{
    int status = 0;
    const bool ended = tiny::child_ended(session_command_pid, &status);
    const bool succeeded = WIFEXITED(status) && WEXITSTATUS(status) == 0;
    const bool failed = ended && !succeeded;
    const bool late = SessionEnd::Clock::now() - session_command_at >
                      session_command_wait;
    if (failed) {
        wm_session.show_failure(
                session_command_title, session_command_line,
                WIFEXITED(status)
                        ? "failed (exit status " +
                                  std::to_string(WEXITSTATUS(status)) + ")."
                        : std::string("was killed."));
    }
    if (ended || late) { // a command that goes on runs the system down
        timers.cancel(session_watch_timer);
        session_watch_timer = 0;
        session_command_pid = -1;
    }
}

void Manager::set_wallpaper_command(std::vector<std::string> command,
                                    bool follows_theme)
{
    wallpaper_command = std::move(command);
    wallpaper_follows_theme = follows_theme;
    run_wallpaper();
}

void Manager::run_wallpaper()
{
    std::vector<std::string> argv = wallpaper_command;
    if (!argv.empty() && wallpaper_follows_theme) {
        argv.emplace_back("--style");
        argv.emplace_back(variant_name(tiny::theme.get_variant()));
    }
    run_program(argv); // nothing when there is no wallpaper
}

void Manager::set_hot_corner(const std::string& action)
{
    hot_corner_action = action;
    if (!wm_hot_corner.get_realized()) {
        return;
    }
    if (action.empty() && wm_hot_corner.get_maped()) {
        wm_hot_corner.unmap();
    } else if (!action.empty() && !wm_hot_corner.get_maped()) {
        wm_hot_corner.map();
        XRaiseWindow(display, wm_hot_corner.get_window());
        wm_hot_corner.settle(); // the pointer may rest in the corner already
    }
}

void Manager::arm_dock_hide()
{
    dock_hide_timer = timers.after(dock_hide_delay, [this] {
        dock_hide_timer = 0;
        if (dock_busy()) { // a menu or a drag: ask again later
            arm_dock_hide();
            return;
        }
        dock_revealed = false;
        update_dock_visibility();
        restack_layers(); // a dock that stays is not over a full screen now
    });
}

bool Manager::dock_busy()
{
    // a menu of the dock, or an icon that is being dragged, keeps it; so does
    // the pointer that is still there (a tooltip or a toast that came over
    // the strip under it made it leave)
    return wm_dock.get_menu().get_maped() ||
           wm_dock.get_windows_menu().get_maped() ||
           (dock_revealed && is_button_down && is_button_down()) ||
           (dock_revealed && is_pointer_at_dock && is_pointer_at_dock());
}

void Manager::set_dock_mode(DockMode mode)
{
    const bool was_revealed = dock_revealed;
    dock_mode = mode;
    dock_revealed = false;
    timers.cancel(dock_show_timer);
    timers.cancel(dock_hide_timer);
    dock_show_timer = 0;
    dock_hide_timer = 0;
    update_dock_visibility();
    if (was_revealed) { // it is not over a full screen window any more
        restack_layers();
    }
}

bool Manager::changes_stacking(int type, ::Window window) const
{
    if (type != ConfigureNotify && type != MapNotify) {
        return false;
    }
    if (!monitor_labels.is_shown() && !wm_osd.get_maped() &&
        !wm_toasts.get_maped()) {
        return false;
    }
    return !monitor_labels.owns(window) && window != wm_toasts.get_window() &&
           window != wm_dock_reveal.get_window() &&
           window != wm_hot_corner.get_window() &&
           window != wm_osd.get_window();
}

tiny::Rect Manager::osd_area() const
{
    tiny::Rect area = work_areas.at(choice.primary);
    if (dock_mode != DockMode::Off && wm_dock.get_realized()) {
        // also when it hides now: the display does not move with it
        area.height = std::max(
                0, std::min(area.y + area.height, dock_area().y) - area.y);
    }
    return area;
}

void Manager::show_osd(const OsdContent& content,
                       std::chrono::milliseconds time)
{
    if (!wm_osd.get_realized()) {
        wm_osd.realize(root, 0, 0);
    }
    wm_osd.show(content, osd_area(), time);
}

tiny::Rect Manager::dock_area() const
{
    return wm_dock.area();
}

void Manager::update_dock_visibility()
{
    if (!wm_dock.get_realized()) {
        return;
    }
    const auto rect_of = [this](::Window window) {
        XWindowAttributes attrs;
        if (window == None || !XGetWindowAttributes(display, window, &attrs)) {
            return tiny::Rect{0, 0, 0, 0};
        }
        return tiny::Rect{attrs.x, attrs.y,
                          attrs.width + 2 * attrs.border_width,
                          attrs.height + 2 * attrs.border_width};
    };
    bool covered = false;
    if (dock_mode == DockMode::AutoHide && active && !active->get_minimized()) {
        // the dock is centered at the bottom (`Dock::resize`): no request
        const tiny::Rect dock_rect = dock_area();
        covered = overlaps(rect_of(active->frame()), dock_rect);
    }
    bool shown = dock_shown(dock_mode, covered, dock_revealed);
    if (!shown && dock_busy() && wm_dock.get_maped()) {
        shown = true;
    }
    if (shown && !wm_dock.get_maped()) {
        wm_dock.map();
    } else if (!shown && wm_dock.get_maped()) {
        wm_dock.unmap();
    }
    // the strip is there while the dock hides, and under the dock that it
    // brought back: the pointer at the edge, below the dock, still keeps it
    const bool strip =
            dock_mode == DockMode::AutoHide && (!shown || dock_revealed);
    if (strip) {
        // as wide as the dock: the pointer that goes up from it is over the
        // dock
        const tiny::Rect area = dock_area();
        const tiny::Rect& primary = monitors[choice.primary].area;
        XMoveResizeWindow(display, wm_dock_reveal.get_window(), area.x,
                          primary.y + primary.height - shell_theme.dock_reveal,
                          x_dim(area.width), x_dim(shell_theme.dock_reveal));
    }
    if (!strip) { // no strip, nothing to wait for
        timers.cancel(dock_show_timer);
        dock_show_timer = 0;
    }
    if (strip && !wm_dock_reveal.get_maped()) {
        wm_dock_reveal.map();
        XRaiseWindow(display, wm_dock_reveal.get_window());
    } else if (!strip && wm_dock_reveal.get_maped()) {
        wm_dock_reveal.unmap();
    }
}

void Manager::set_clock_format(const std::string& format)
{
    timers.cancel(clock_timer);
    clock_timer = 0;
    if (wm_clock) { // the panel must not keep a pointer to the deleted label
        wm_panel.remove(wm_clock.get());
        wm_clock.reset();
    }
    if (format.empty()) {
        return;
    }
    if (!wm_panel.get_realized()) {
        return;
    }
    wm_clock = std::make_unique<ClockLabel>(format);
    wm_clock->on_open = [this] { open_notification_dialog(); };
    wm_panel.add_applet(wm_clock.get(), PanelGroup::Clock);
    wm_clock->set_events();
    tick_clock();
}

void Manager::set_keyboard_indicator(bool enable)
{
    if (wm_keyboard) { // the panel must not keep a pointer to the deleted widget
        wm_panel.remove(wm_keyboard.get());
        wm_keyboard.reset();
    }
    if (!enable || !wm_panel.get_realized()) {
        return;
    }
    if (!xkb) {
        xkb = std::make_unique<XkbGroups>(display);
    }
    if (!xkb->available()) {
        tiny::error("The X server has no XKB, there is no keyboard layout in "
                    "the panel");
        return;
    }
    xkb->select_events();
    wm_keyboard = std::make_unique<KeyboardIndicator>();
    wm_keyboard->on_choose = [this](size_t group) { xkb->lock(group); };
    wm_keyboard->set_groups(xkb->read());
    wm_panel.add_applet(wm_keyboard.get(), PanelGroup::Keyboard, 0,
                        "Keyboard layout");
    wm_keyboard->set_events();
}

void Manager::set_clock_position(ClockPosition position)
{
    wm_panel.set_clock_position(position);
}

void Manager::set_week_start(WeekStart start)
{
    week_start = start; // the dialog is made again at every opening
}

void Manager::set_notification_count(NotificationCount count)
{
    notification_count = count;
    refresh_notifications();
}

void Manager::set_applications_menu(bool enable)
{
    wm_panel.set_applications_menu(enable);
}

void Manager::set_system_tray(bool enable)
{
    tray_wanted = enable;
    make_xembed_tray();
    show_status_area();
}

void Manager::make_xembed_tray()
{
    wm_tray.reset();
    if (!tray_wanted || !wm_panel.get_realized()) {
        return;
    }
    auto tray = std::make_unique<Tray>(wm_panel, root, XDefaultScreen(display));
    tray->is_taken = [this](::Window window) {
        return wm_windows.count(window) > 0 || wm_docks.count(window) > 0 ||
               wm_desktops.count(window) > 0 || wm_popups.count(window) > 0;
    };
    if (!tray->acquire()) {
        tiny::error("Another system tray runs, there is no tray in the panel");
        return;
    }
    wm_tray = std::move(tray);
}

void Manager::set_status_area(std::unique_ptr<StatusArea> area)
{
    status_area = std::move(area);
    show_status_area();
}

void Manager::show_status_area()
{
    if (!status_area || !wm_panel.get_realized()) {
        return;
    }
    status_area->set_screen(monitors[choice.primary].area);
    status_area->show(tray_wanted);
}

void Manager::set_xsettings(bool enable,
                            std::function<std::vector<XSetting>(Variant)> make,
                            std::optional<Variant> variant)
{
    xsettings_source = std::move(make);
    if (!enable || !xsettings_source) {
        wm_xsettings.reset();
        return;
    }
    const std::vector<XSetting> settings =
            xsettings_source(variant.value_or(tiny::theme.get_variant()));
    if (wm_xsettings) { // the programs get the change, the owner stays
        wm_xsettings->set(settings);
        return;
    }
    auto owner =
            std::make_unique<XSettings>(display, root, XDefaultScreen(display));
    owner->set(settings);
    if (!owner->acquire()) {
        tiny::error("Another manager of settings runs, the programs are not "
                    "told the look");
        return;
    }
    wm_xsettings = std::move(owner);
}

void Manager::tick_clock()
{
    wm_clock->update();
    clock_timer = timers.after(ClockLabel::until_next_minute(),
                               [this] { tick_clock(); });
}

void Manager::on_root_configure(const XConfigureEvent& e)
{
    if (e.window != root ||
        (e.width == screen_width && e.height == screen_height)) {
        return; // a window, or the root moved without a new size
    }
    screen_width = e.width;
    screen_height = e.height;
    update_monitors();
    update_work_area(); // the struts are measured from the new edges
    update_dock_visibility();
    run_wallpaper();
}

void Manager::on_monitors_changed(const XEvent& e)
{
    accept_monitor_event(e); // Xlib learns the new size
    update_monitors();
    run_wallpaper();
}

void Manager::set_monitors(const std::string& primary,
                           const std::string& secondary, Placement where)
{
    primary_spec = primary;
    secondary_spec = secondary;
    placement = where;
    placement_asked.clear();
    placed_primary.clear();
    placed_secondary.clear();
    update_monitors(true);
}

void Manager::show_monitor_numbers()
{
    monitor_labels.show(root, monitors, choice.primary, work_areas);
}

void Manager::hide_monitor_numbers()
{
    monitor_labels.hide();
}

void Manager::update_monitors(bool force)
{
    const Monitors now = read_monitors(display, root);
    const auto same = [](const Monitors& a, const Monitors& b) {
        return a.size() == b.size() &&
               std::equal(a.begin(), a.end(), b.begin(),
                          [](const Monitor& x, const Monitor& y) {
                              return x.name == y.name &&
                                     x.primary == y.primary &&
                                     x.area.x == y.area.x &&
                                     x.area.y == y.area.y &&
                                     x.area.width == y.area.width &&
                                     x.area.height == y.area.height;
                          });
    };
    const MonitorChoice chosen =
            choose_monitors(now, primary_spec, secondary_spec);
    if (placement != Placement::Keep && chosen.secondary) {
        // the layout changes the monitors and their numbers, so the outputs
        // are the ones that were chosen the first time
        const auto pinned_primary = find_monitor(now, placed_primary);
        const auto pinned_secondary = find_monitor(now, placed_secondary);
        size_t move = *chosen.secondary;
        size_t to = chosen.primary;
        if (pinned_primary && pinned_secondary) {
            to = *pinned_primary;
            move = *pinned_secondary;
        } else {
            placed_primary = now[to].name;
            placed_secondary = now[move].name;
        }
        // the event that follows comes here again; the same command is not
        // started twice in a row
        const auto command = placement_command(now[move], now[to], placement);
        if (!command.empty() && command != placement_asked) {
            placement_asked = command;
            run_program(command);
        } else if (command.empty()) {
            placement_asked.clear();
        }
    }
    if (!force && same(now, monitors) && chosen.primary == choice.primary) {
        return;
    }
    monitors = now;
    choice = chosen;
    work_areas.clear();
    for (const auto& entry : wm_windows) {
        entry.second->drop_fullscreen_span(); // the numbers mean other places
    }
    arrange_shell();
}

void Manager::arrange_shell()
{
    const tiny::Rect primary = monitors[choice.primary].area;
    wm_panel.place(primary);
    wm_dock.set_screen(primary);
    if (wm_dock_reveal.get_realized()) {
        XMoveResizeWindow(display, wm_dock_reveal.get_window(), primary.x,
                          primary.y + primary.height - shell_theme.dock_reveal,
                          x_dim(primary.width), x_dim(shell_theme.dock_reveal));
    }
    if (wm_hot_corner.get_realized()) {
        XMoveWindow(display, wm_hot_corner.get_window(), primary.x, primary.y);
        wm_hot_corner.settle();
    }
    wm_run.set_screen(primary);
    wm_session.set_screen(primary);
    wm_switcher.set_screen(primary);
    wm_launcher.set_screen(primary);
    if (status_area) {
        status_area->set_screen(primary);
    }
    publish_panel_strut();
    update_work_area();
    update_dock_visibility();
    if (monitor_labels.is_shown()) { // the monitors moved or came and went
        monitor_labels.show(root, monitors, choice.primary, work_areas);
    }
}

Window::MonitorAreas Manager::areas_at(const tiny::Rect& frame) const
{
    const size_t at = monitor_of(monitors, frame);
    return {at < work_areas.size() ? work_areas[at] : work_area,
            monitors[at].area};
}

size_t Manager::pointer_monitor() const
{
    ::Window pointer_root;
    ::Window child;
    int x = 0;
    int y = 0;
    int window_x;
    int window_y;
    unsigned int buttons;
    XQueryPointer(display, root, &pointer_root, &child, &x, &y, &window_x,
                  &window_y, &buttons);
    return monitor_at(monitors, x, y);
}

void Manager::check_lock()
{
    lock_guard->check();
    if (!lock_guard->running() && lock_timer != 0) {
        timers.cancel(lock_timer);
        lock_timer = 0;
        if (logind) {
            logind->set_locked_hint(false);
        }
    }
}

void Manager::lock_screen()
{
    check_lock(); // one that was just unlocked does not count
    lock_asked_at = SleepDelay::Clock::now();
    lock_guard->lock();
    if (lock_guard->running() && lock_timer == 0) {
        if (logind) {
            logind->set_locked_hint(true);
        }
        // the lock is watched until it says it is unlocked
        lock_timer = timers.every(std::chrono::milliseconds(500),
                                  [this] { check_lock(); });
    }
}

void Manager::release_input()
{
    wm_panel.menu_main.unmap();
    wm_panel.menu_applications.unmap();
    wm_panel.close_overflow_list();
    if (status_area) {
        status_area->close_menu();
    }
    close_switcher(false);
    if (drag_by_click) {
        end_click_drag(true);
    }
    stop_move_resize();         // the client is told where it is now
    session_release_keyboard(); // the buttons of the question still work
}

void Manager::on_lock_request()
{
    check_lock();
    if (!lock_guard->running() && lock_asked_at &&
        SleepDelay::Clock::now() - *lock_asked_at < lock_request_pause) {
        return;
    }
    release_input();
    lock_screen();
}

void Manager::on_prepare_for_sleep(bool going)
{
    sleep_delay.cancel();
    timers.cancel(delay_timer);
    delay_timer = 0;
    if (!going) {
        return;
    }
    // the computer sleeps now: a suspend of the menu that still waits for the
    // lock must not put it to sleep again after it woke up
    sleep_request.cancel();
    timers.cancel(sleep_timer);
    sleep_timer = 0;
    if (!lock_before_sleep) {
        return; // nothing holds up the sleep
    }
    release_input();
    check_lock();
    const bool taken = !lock_guard->running() && keyboard_held();
    lock_screen();
    sleep_delay.begin(taken);
    delay_timer = timers.every(std::chrono::milliseconds(100),
                               [this] { check_sleep_delay(); });
}

void Manager::check_sleep_delay()
{
    const SleepRequest::Lock state = lock_state();
    if (!sleep_delay.check(state)) {
        return;
    }
    timers.cancel(delay_timer);
    delay_timer = 0;
    if (state != SleepRequest::Lock::Covering) {
        tiny::error("The screen is not locked, the computer sleeps anyway");
    }
    if (logind) {
        logind->sleep_ready();
    }
}

SleepRequest::Lock Manager::lock_state()
{
    if (!lock_guard->running() && lock_guard->failed()) {
        return SleepRequest::Lock::Failed;
    }
    if (screen_locked()) {
        return SleepRequest::Lock::Covering;
    }
    return lock_guard->running() ? SleepRequest::Lock::Starting
                                 : SleepRequest::Lock::Returned;
}

bool Manager::sleep_computer(const std::string& title, PowerAction action)
{
    // one thing at a time: not while the session ends, nor asked twice
    if (!can_do(action) || !session.idle() || sleep_request.pending()) {
        return false;
    }
    if (!logind_decides(action)) {
        const std::string problem = command_problem(power_command(action));
        if (!problem.empty()) {
            wm_session.show_failure(title, power_command(action), problem);
            return false;
        }
    }
    close_switcher(false); // the shell lets the keyboard go
    check_lock();
    // a program that holds the keyboard keeps the lock out, but under the
    // window of the lock its grab would look like the one of the lock
    if (!lock_guard->running() && keyboard_held()) {
        tiny::error("%s: another program holds the keyboard, the computer "
                    "stays awake",
                    title.c_str());
        wm_session.show_message(title + " failed",
                                "The screen could not be locked.",
                                "Another program holds the keyboard.");
        return false;
    }
    sleep_title = title;
    sleep_action = action;
    lock_screen();
    sleep_request.begin();
    timers.cancel(sleep_timer);
    sleep_timer = timers.every(std::chrono::milliseconds(100),
                               [this] { check_sleep(); });
    return true;
}

bool Manager::sleep_for_plugin(PowerAction action)
{
    return sleep_computer(
            action == PowerAction::Suspend ? "Suspend" : "Hibernate", action);
}

void Manager::check_sleep()
{
    const auto step = sleep_request.check(lock_state());
    if (step == SleepRequest::Step::Wait && sleep_request.pending()) {
        return;
    }
    timers.cancel(sleep_timer);
    sleep_timer = 0;
    if (step == SleepRequest::Step::Sleep) {
        do_power(sleep_action, sleep_title);
    } else if (step == SleepRequest::Step::Abort) {
        tiny::error("%s: the screen is not locked, the computer stays awake",
                    sleep_title.c_str());
        wm_session.show_message(sleep_title + " failed",
                                "The screen is not locked.",
                                "See [commands] lock and tiny-lock --probe.");
    }
}

bool Manager::screen_locked()
{
    ::Window root_return = None;
    ::Window parent_return = None;
    ::Window* children = nullptr;
    unsigned int count = 0;
    XWindowAttributes screen;
    if (XGetWindowAttributes(display, root, &screen) == 0 ||
        XQueryTree(display, root, &root_return, &parent_return, &children,
                   &count) == 0) {
        return false;
    }
    bool covered = false;
    for (unsigned int i = 0; i < count && !covered; ++i) {
        XWindowAttributes window;
        covered =
                (!screen_blank || children[i] != screen_blank->get_window()) &&
                XGetWindowAttributes(display, children[i], &window) != 0 &&
                window.override_redirect && window.c_class == InputOutput &&
                window.map_state == IsViewable && window.x <= 0 &&
                window.y <= 0 && window.x + window.width >= screen.width &&
                window.y + window.height >= screen.height;
    }
    if (children != nullptr) {
        XFree(children);
    }
    // the lock holds the keyboard
    return covered && keyboard_held();
}

bool Manager::keyboard_held()
{
    // a try of ours is let go at once, and tiny-lock tries again when it comes
    // in that moment
    const int grab = XGrabKeyboard(display, root, False, GrabModeAsync,
                                   GrabModeAsync, CurrentTime);
    if (grab == GrabSuccess) {
        XUngrabKeyboard(display, CurrentTime);
        XFlush(display);
    }
    return grab == AlreadyGrabbed;
}

bool Manager::idle_counter()
{
    if (!idle_time) {
        idle_time = std::make_unique<IdleTime>(display);
        if (!idle_time->available()) {
            tiny::error("This X server has no IDLETIME counter, the screen is "
                        "not blanked and not locked when idle");
        }
    }
    return idle_time->available();
}

void Manager::update_screen_blank()
{
    timers.cancel(blank_timer);
    blank_timer = 0;
    if (display_off <= std::chrono::minutes::zero() || !idle_counter()) {
        blank_lock.reset();
        if (screen_blank) {
            screen_blank->hide();
        }
        return;
    }
    if (!screen_blank) {
        screen_blank = std::make_unique<ScreenBlank>(display);
    }
    if (!blank_lock) {
        blank_lock = std::make_unique<IdleLock>(IdleLock::Hooks{
                [this] { return idle_time->idle(); },
                // the lock covers the screen itself
                [this] {
                    return screen_blank->shown() || lock_guard->running();
                },
                [this] { screen_blank->show(); }});
    }
    blank_lock->set_limit(
            std::chrono::duration_cast<IdleLock::Duration>(display_off));
    check_screen_blank();
}

void Manager::check_screen_blank()
{
    blank_timer = 0;
    if (!blank_lock) {
        return;
    }
    if (screen_blank->shown()) {
        // the window takes no input: the first key or move of the pointer is
        // seen in the idle time. A lock that runs covers it with its own
        // window, so the cover stays until the input (the lock may not be
        // mapped yet).
        const auto idle = idle_time->idle();
        if (!idle || *idle < blank_lock->get_limit()) {
            screen_blank->hide();
        }
    }
    // looking may cover the screen
    const auto wait =
            screen_blank->shown() ? std::nullopt : blank_lock->check();
    const bool covered = screen_blank->shown();
    if (!covered) {
        // no idle time to read: try again later, not never
        blank_timer = timers.after(
                wait.value_or(IdleLock::Duration(std::chrono::seconds(30))),
                [this] { check_screen_blank(); });
        return;
    }
    // shown: look often, so the input ends it at once, and keep it on top
    // of what came up since and the size of the screen
    if (!lock_guard->running()) { // the window of the lock is above it
        screen_blank->show();
    }
    blank_timer = timers.after(std::chrono::milliseconds(500),
                               [this] { check_screen_blank(); });
}

void Manager::set_lock_delay(std::chrono::minutes delay)
{
    lock_delay = delay;
    update_idle_lock();
}

void Manager::update_idle_lock()
{
    timers.cancel(idle_timer);
    idle_timer = 0;
    if (lock_delay < std::chrono::minutes::zero()) {
        idle_lock.reset();
        return;
    }
    // the time to the switch off of the display: the setting, or what the
    // X server has when the setting is not there
    std::chrono::seconds off{0};
    if (display_off > std::chrono::minutes::zero()) {
        off = display_off;
    } else if (display_off < std::chrono::minutes::zero() && use_dpms) {
        // with `dpms = no` the shell does not even ask the server
        off = power().timeout().value_or(std::chrono::seconds::zero());
    }
    const auto limit = off + lock_delay;
    if (limit <= std::chrono::seconds::zero()) {
        idle_lock
                .reset(); // the display never goes off, so there is no "at once"
        return;
    }
    if (!idle_counter()) {
        idle_lock.reset();
        return;
    }
    if (!idle_lock) {
        idle_lock = std::make_unique<IdleLock>(
                IdleLock::Hooks{[this] { return idle_time->idle(); },
                                [this] { return lock_guard->running(); },
                                [this] { lock_screen(); }});
    }
    idle_lock->set_limit(std::chrono::duration_cast<IdleLock::Duration>(limit));
    check_idle_lock();
}

void Manager::set_portal_settings(std::unique_ptr<PortalSettings> portal)
{
    portal_settings = std::move(portal);
}

void Manager::set_idle_inhibitor(std::unique_ptr<IdleInhibitor> inhibitor)
{
    idle_inhibitor = std::move(inhibitor);
    if (idle_inhibitor) {
        idle_inhibitor->on_changed = [this] { update_idle_inhibit(); };
    }
    update_idle_inhibit();
}

void Manager::set_notification_center(
        std::unique_ptr<NotificationCenter> center)
{
    timers.cancel(notification_timer);
    notification_timer = 0;
    timers.cancel(notification_dialog_timer);
    notification_dialog_timer = 0;
    notification_dialog.reset();
    if (wm_notifications) { // the panel must not keep a pointer to it
        wm_panel.remove(wm_notifications.get());
        wm_notifications.reset();
    }
    wm_toasts.on_pick = nullptr;
    wm_toasts.on_action = nullptr;
    wm_toasts.on_close = nullptr;
    wm_toasts.pictures = nullptr;
    notification_center = std::move(center);
    if (!notification_center) {
        if (wm_toasts.get_realized()) {
            wm_toasts.unmap();
        }
        return;
    }
    NotificationCenter* shown = notification_center.get();
    wm_toasts.on_pick = [this, shown](uint32_t id) {
        pick_notification(*shown, id);
    };
    wm_toasts.on_action = [shown](uint32_t id, const std::string& key) {
        shown->invoke(id, key, {});
    };
    // the cross: the user does not want it, the program is told so
    wm_toasts.on_close = [shown](uint32_t id) {
        shown->store().close(id, CloseReason::Dismissed);
    };
    wm_toasts.pictures = [this](const Notification& note, int image_side,
                                int app_side) {
        if (!notification_icons) {
            notification_icons = tray_icon_theme();
        }
        return notification_pictures(
                note, *notification_icons,
                [this](const std::string& id) {
                    const xdg::Application* app =
                            wm_launcher.find_application(id);
                    return app == nullptr ? std::string() : app->entry.icon;
                },
                image_side, app_side);
    };
    shown->store().set_quiet(notifications_quiet);
    shown->on_changed = [this] {
        if (notification_timer == 0) {
            notification_timer =
                    timers.after(std::chrono::milliseconds(0), [this] {
                        notification_timer = 0;
                        refresh_notifications();
                    });
        }
    };
    if (wm_panel.get_realized()) {
        wm_notifications = std::make_unique<NotificationCounter>(&wm_icons);
        wm_notifications->set_quiet(notifications_quiet);
        wm_notifications->on_open = [this] { open_notification_dialog(); };
        wm_panel.add_applet(wm_notifications.get(), PanelGroup::Clock, 1,
                            "Notifications");
        wm_notifications->set_events();
    }
    refresh_notifications();
}

void Manager::refresh_notifications()
{
    if (!notification_center) {
        return;
    }
    const NotificationStore& store = notification_center->store();
    if (wm_notifications) {
        wm_notifications->set_count(store.count());
        const bool shown = notification_count == NotificationCount::Shown ||
                           (notification_count == NotificationCount::Auto &&
                            store.count() > 0);
        wm_panel.set_applet_shown(wm_notifications.get(), shown);
    }
    if (notification_dialog && notification_dialog->get_maped() &&
        notification_dialog->list() != nullptr && store.count() == 0) {
        // the cards are gone, the calendar stays
        reopen_notification_dialog();
    }
    if (!wm_toasts.get_realized()) {
        wm_toasts.realize(root, 0, 0);
    }
    if (screen_locked()) {
        // a card over the lock would tell what is in the notifications to
        // whoever stands there; they wait in the list
        wm_toasts.unmap();
        return;
    }
    if (notification_dialog && notification_dialog->get_maped()) {
        wm_toasts.unmap();
        return;
    }
    wm_toasts.update(store, work_areas.at(choice.primary));
}

void Manager::set_state_file(std::string file)
{
    state_path = std::move(file);
    if (state_path.empty()) {
        return;
    }
    notifications_quiet = read_state(state_path).notifications_quiet;
    apply_notifications_quiet();
}

void Manager::apply_notifications_quiet()
{
    if (notification_center) {
        notification_center->store().set_quiet(notifications_quiet);
        // the popups that are shown go
        refresh_notifications();
    }
    if (wm_notifications) {
        wm_notifications->set_quiet(notifications_quiet);
    }
}

void Manager::set_notifications_quiet(bool quiet)
{
    notifications_quiet = quiet;
    apply_notifications_quiet();
    if (!state_path.empty() && !write_state(state_path, {quiet})) {
        fprintf(stderr, "Can't write %s\n", state_path.c_str());
    }
}

void Manager::reopen_notification_dialog()
{
    // the popups are not to flash between the two
    reopening_dialog = true;
    notification_dialog->unmap();
    open_notification_dialog();
    reopening_dialog = false;
}

void Manager::open_notification_dialog()
{
    if (notification_dialog && notification_dialog->get_maped()) {
        return;
    }
    // always at the same place: under the middle of the panel, whichever
    // button opened it
    XWindowAttributes at;
    if (XGetWindowAttributes(display, wm_panel.get_window(), &at) == 0) {
        return;
    }
    const int middle = at.x + at.width / 2;
    const int bottom = at.y + at.height;
    std::vector<Notification> notes;
    NotificationCenter* shown = notification_center.get();
    // over the lock the cards would tell what is in the notifications
    if (shown != nullptr && !screen_locked()) {
        notes = NotificationListView::notes_of(shown->store());
    }
    // made again at every click, so it shows the day and what is there
    notification_dialog = std::make_unique<NotificationDialog>(
            date_of(std::chrono::system_clock::to_time_t(
                    std::chrono::system_clock::now())),
            week_start, std::move(notes), shown != nullptr);
    if (shown != nullptr) {
        notification_dialog->on_closed = [this] {
            // the popups that waited under the dialog come back
            if (!reopening_dialog) {
                refresh_notifications();
            }
        };
        notification_dialog->set_quiet(notifications_quiet);
        notification_dialog->on_quiet = [this](bool quiet) {
            set_notifications_quiet(quiet);
        };
        notification_dialog->on_pick = [this, shown](uint32_t id) {
            pick_notification(*shown, id);
        };
        notification_dialog->on_action = wm_toasts.on_action;
        notification_dialog->pictures = wm_toasts.pictures;
        notification_dialog->on_clear = [this, shown] {
            group_choices.clear();
            shown->store().clear();
        };
        // a change of the list: the dialog is made again, but not from its
        // own click
        const auto reopen_later = [this] {
            timers.cancel(notification_dialog_timer);
            notification_dialog_timer =
                    timers.after(std::chrono::milliseconds(0), [this] {
                        notification_dialog_timer = 0;
                        if (notification_dialog &&
                            notification_dialog->get_maped()) {
                            reopen_notification_dialog();
                        }
                    });
        };
        // the cross or the clear of a group: the cards go
        const auto close_cards =
                [shown, reopen_later](const std::vector<uint32_t>& ids) {
                    for (const uint32_t id : ids) {
                        shown->store().close(id, CloseReason::Dismissed);
                    }
                    reopen_later();
                };
        notification_dialog->on_close = [close_cards](uint32_t id) {
            close_cards({id});
        };
        notification_dialog->on_toggle_group =
                [this, reopen_later](const std::string& key, bool open) {
                    group_choices[key] = open;
                    reopen_later();
                };
        notification_dialog->on_clear_group = close_cards;
    }
    // the cards under the panel, within the work area of the monitor
    const tiny::Rect& area = work_areas.at(choice.primary);
    notification_dialog->set_group_choices(group_choices);
    notification_dialog->set_room(area.y + area.height - bottom);
    notification_dialog->realize(root);
    notification_dialog->set_events();
    notification_dialog->open_under(middle, bottom);
    // the cards are in the dialog, the popups would lie over it
    wm_toasts.unmap();
}

bool Manager::idle_inhibited() const
{
    return idle_inhibitor && idle_inhibitor->inhibited();
}

void Manager::update_idle_inhibit()
{
    const bool wanted = idle_inhibited();
    if (wanted == (awake_timer != 0)) {
        return;
    }
    if (wanted) {
        awake_timer =
                timers.every(awake_interval, [this] { keep_display_awake(); });
    } else {
        timers.cancel(awake_timer);
        awake_timer = 0;
    }
    // at once, and at the end: the times count from the end of the video
    keep_display_awake();
}

void Manager::keep_display_awake()
{
    // a screen that is dark or locked is not woken: the video may play on
    // behind it. With `dpms = no` the server is not asked about DPMS.
    if (lock_guard->running() || (screen_blank && screen_blank->shown()) ||
        (use_dpms && power().dark())) {
        return;
    }
    XResetScreenSaver(display);
    XFlush(display);
}

tiny::DisplayPower& Manager::power()
{
    if (!display_power) {
        display_power = std::make_unique<tiny::DisplayPower>(display);
    }
    return *display_power;
}

void Manager::set_dpms(bool use)
{
    use_dpms = use;
}

void Manager::set_display_off(std::chrono::minutes after)
{
    display_off = after;
    // without DPMS the server keeps what it has
    apply_display_power(use_dpms ? after : std::chrono::minutes(-1));
    update_screen_blank();
    update_idle_lock(); // the lock follows the display
}

void Manager::apply_display_power(std::chrono::minutes after)
{
    if (after < std::chrono::minutes::zero() && !display_power) {
        return; // the server keeps what it has
    }
    tiny::DisplayPower& dpms = power();
    if (!dpms.available()) {
        if (after > std::chrono::minutes::zero()) {
            tiny::error("[display] off_after: this X server has no DPMS, the "
                        "display is not switched off");
        }
        return;
    }
    if (after < std::chrono::minutes::zero()) {
        // "Unchanged": what the server had before goes back
        if (display_power_before) {
            dpms.set_timeout(display_power_before->value_or(
                    std::chrono::seconds::zero()));
            display_power_before.reset();
        }
        return;
    }
    if (!display_power_before) {
        display_power_before = dpms.timeout();
    }
    if (!dpms.set_timeout(
                std::chrono::duration_cast<std::chrono::seconds>(after))) {
        tiny::error("[display] off_after: the X server did not accept it");
    }
}

void Manager::check_idle_lock()
{
    idle_timer = 0;
    if (!idle_lock) {
        return;
    }
    if (const auto wait = idle_lock->check()) {
        idle_timer = timers.after(*wait, [this] { check_idle_lock(); });
    }
}

void Manager::run_program(const std::vector<std::string>& argv)
{
    if (argv.empty() || argv.front().empty()) {
        return;
    }
    // no shell and no splitting, the path of the program can have a blank
    if (tiny::spawn(argv) < 0) {
        tiny::error("Can't run '%s': %s", argv.front().c_str(),
                    strerror(errno));
    }
}

bool Manager::is_alt(unsigned int keycode) const
{
    return keycode == XKeysymToKeycode(display, XK_Alt_L) ||
           keycode == XKeysymToKeycode(display, XK_Alt_R);
}

void Manager::grab_shortcuts(bool grab)
{
    for (const GrabbedKey& key : shortcut_keys) { // the keys of the last grab
        tiny::x_ungrab_key(display, key.code, key.modifiers, root);
    }
    shortcut_keys.clear();
    semicolons.clear();
    if (!grab) {
        return;
    }
    const auto add = [this](KeyCode code, unsigned int modifiers) {
        if (code != 0) { // the keyboard has no such key
            shortcut_keys.push_back({code, modifiers});
        }
    };
    const auto key_of = [this](KeySym keysym) {
        return XKeysymToKeycode(display, keysym);
    };
    // Alt + Tab, Shift + Alt + Tab
    add(key_of(XK_Tab), Mod1Mask);
    add(key_of(XK_Tab), ShiftMask | Mod1Mask);
    // Alt + F2
    add(key_of(XK_F2), Mod1Mask);
    // Alt + Space, the window menu
    add(key_of(XK_space), Mod1Mask);
    // Super + L, lock the screen
    add(key_of(XK_l), Mod4Mask);
    // Super + T, a terminal
    add(key_of(XK_t), Mod4Mask);
    // Super + D, show the desktop
    add(key_of(XK_d), Mod4Mask);
    // Super alone opens the launcher, so a shortcut with Super is not passed
    // to an application
    add(key_of(XK_Super_L), 0);
    add(key_of(XK_Super_R), 0);

    // Alt + ; and Shift + Alt + ; on the keys that make a semicolon
    int first = 0;
    int last = 0;
    XDisplayKeycodes(display, &first, &last);
    int per_key = 0;
    KeySym* map = XGetKeyboardMapping(display, static_cast<KeyCode>(first),
                                      last - first + 1, &per_key);
    if (map != nullptr) {
        // Only the keys that type ; with no other modifier: the first level
        // of the first two groups (the core mapping has them at 0 and 2).
        // Alt + a key that has ; on a shifted level or behind AltGr is a
        // shortcut of an application, or a character the user types with it.
        for (int code = first; code <= last; ++code) {
            for (int i = 0; i < per_key && i < 4; i += 2) {
                if (map[(code - first) * per_key + i] == XK_semicolon) {
                    semicolons.push_back(static_cast<KeyCode>(code));
                    break;
                }
            }
        }
        XFree(map);
    }
    for (const KeyCode code : semicolons) {
        add(code, Mod1Mask);
        add(code, Mod1Mask | ShiftMask);
    }
    for (const GrabbedKey& key : shortcut_keys) {
        tiny::x_grab_key(display, key.code, key.modifiers, root);
    }
}

bool Manager::is_semicolon(unsigned int keycode) const
{
    return std::find(semicolons.begin(), semicolons.end(), keycode) !=
           semicolons.end();
}

void Manager::on_mapping_notify(XMappingEvent& e)
{
    XRefreshKeyboardMapping(&e);
    if (e.request == MappingPointer) {
        return;
    }
    // Tab, F2, ;, L, T, D, Super and the keys of the plugins can be other
    // keys now; the old ones are released
    grab_shortcuts(true);
    key_bindings.regrab();
    for (const auto& entry : wm_windows) {
        entry.second->grab_close_key();
    }
}

void Manager::open_switcher(bool windows, bool backwards)
{
    wm_switcher.open(recent_windows(), windows, backwards);
    if (!wm_switcher.is_open()) {
        return; // no window
    }
    // without the grab the release of Alt would not come here
    const bool grabbed =
            XGrabKeyboard(display, root, False, GrabModeAsync, GrabModeAsync,
                          CurrentTime) == GrabSuccess;
    switcher_grabbed = grabbed;
    // a quick tap: Alt was released before the keyboard was ours
    if (!grabbed || !is_alt_down()) {
        close_switcher(true);
    }
}

void Manager::on_switcher_key(const XKeyEvent& xkey)
{
    const bool shift = (xkey.state & ShiftMask) != 0;
    const auto is = [&](KeySym keysym) {
        return xkey.keycode == XKeysymToKeycode(display, keysym);
    };
    if (is(XK_Tab) || is(XK_ISO_Left_Tab)) {
        wm_switcher.next_app(shift);
    } else if (is_semicolon(xkey.keycode)) {
        wm_switcher.next_window(shift);
    } else if (is(XK_Left)) {
        wm_switcher.arrow(Switcher::Arrow::Left);
    } else if (is(XK_Right)) {
        wm_switcher.arrow(Switcher::Arrow::Right);
    } else if (is(XK_Up)) {
        wm_switcher.arrow(Switcher::Arrow::Up);
    } else if (is(XK_Down)) {
        wm_switcher.arrow(Switcher::Arrow::Down);
    } else if (is(XK_Escape)) {
        close_switcher(false); // Alt is released later, it does nothing then
    }
}

void Manager::close_switcher(bool switch_now)
{
    if (!wm_switcher.is_open()) {
        return;
    }
    Window* target = wm_switcher.close();
    if (switcher_grabbed) { // never end a grab that is not ours
        XUngrabKeyboard(display, CurrentTime);
        switcher_grabbed = false;
    }
    if (!switch_now || target == nullptr) {
        return;
    }
    // the first window is the current one, unless it is minimized or nothing
    // has the focus
    const std::vector<Window*> recent = recent_windows();
    const bool current = !recent.empty() && recent.front() == target &&
                         active != nullptr && !target->get_minimized();
    if (!current) {
        focus_window(target);
    }
}

std::string Manager::switcher_name(const Window& window)
{
    if (const xdg::Application* app =
                wm_launcher.find_application(window.get_app_id())) {
        if (!app->entry.name.empty()) {
            return app->entry.name;
        }
    }
    if (!window.get_wm_class().empty()) {
        return window.get_wm_class();
    }
    return menu_title(window.get_wm_name(), 40);
}

SwitcherCell Manager::switcher_icon(const Window& window, int size)
{
    SwitcherCell cell;
    if (size > shell_theme.icon) { // the icon of the theme in the big size
        const xdg::Application* app =
                wm_launcher.find_application(window.get_app_id());
        if (app != nullptr) {
            const Launcher::Icon& icon =
                    wm_launcher.application_icon(*app, size);
            if (icon.picture != None) {
                cell.picture = icon.picture;
                cell.icon_width = icon.width;
                cell.icon_height = icon.height;
                return cell;
            }
        }
    }
    const Window::AppIcon& icon = window.get_app_icon();
    if (icon.picture != None) {
        cell.picture = icon.picture;
        cell.icon_width = icon.width;
        cell.icon_height = icon.height;
    } else {
        cell.pixmap = window.get_icon();
        cell.mask = window.get_icon_mask();
    }
    return cell;
}

bool Manager::is_super(unsigned int keycode) const
{
    return keycode == XKeysymToKeycode(display, XK_Super_L) ||
           keycode == XKeysymToKeycode(display, XK_Super_R);
}

void Manager::on_key_press(const XKeyEvent& xkey)
{
    if (wm_switcher.is_open()) { // the keyboard is ours until Alt is released
        on_switcher_key(xkey);
        key_done = true;
        return;
    }
    /* a special key that a plugin took (the volume, the brightness) */
    if (key_bindings.press(xkey)) {
        key_done = true;
        return;
    }
    /* Alt F2 */
    if (xkey.keycode == XKeysymToKeycode(display, XK_F2)) {
        actions.run("run-dialog");
        key_done = true;
        return;
    }
    /* Alt + Space, the window menu of the active window */
    if (xkey.keycode == XKeysymToKeycode(display, XK_space) &&
        xkey.state & Mod1Mask) {
        actions.run("window-menu");
        key_done = true;
        return;
    }
    /* Super + L, lock the screen (Super is held, so it must not open the
     * launcher when it is released) */
    if (xkey.keycode == XKeysymToKeycode(display, XK_l) &&
        xkey.state & Mod4Mask) {
        super_down = false;
        actions.run("lock");
        key_done = true;
        return;
    }
    /* Super + T, a terminal (the same reason as Super + L) */
    if (xkey.keycode == XKeysymToKeycode(display, XK_t) &&
        xkey.state & Mod4Mask) {
        super_down = false;
        actions.run("terminal");
        key_done = true;
        return;
    }
    /* Super + D, show the desktop or bring the windows back (the same reason
     * as Super + L) */
    if (xkey.keycode == XKeysymToKeycode(display, XK_d) &&
        xkey.state & Mod4Mask) {
        super_down = false;
        actions.run("show-desktop");
        key_done = true;
        return;
    }
    /* Super, the launcher opens when the key is released */
    if (is_super(xkey.keycode)) {
        super_down = true;
        key_done = true;
        return;
    }
    /* Alt + Tab or Alt + Shift + Tab; on press, because Alt can be released
     * before Tab and the release would not have the modifier any more */
    if (xkey.keycode == XKeysymToKeycode(display, XK_Tab) &&
        xkey.state & Mod1Mask) {
        open_switcher(false, xkey.state & ShiftMask);
        key_done = true;
        return;
    }
    /* Alt + ;, the windows of the application */
    if (is_semicolon(xkey.keycode) && xkey.state & Mod1Mask) {
        open_switcher(true, xkey.state & ShiftMask);
        key_done = true;
        return;
    }
    key_done = false;
}

void Manager::on_key_release(const XKeyEvent& xkey)
{
    key_bindings.release(xkey);
    if (wm_switcher.is_open()) {
        if (is_alt(xkey.keycode)) {
            close_switcher(true); // the window is switched when Alt is let go
        }
        return;
    }
    if (is_super(xkey.keycode)) {
        if (super_down) {
            actions.run("launcher");
        }
        super_down = false;
        return;
    }
    if (key_done) {
        return; // key is handled in on_key_press
    }

    fprintf(stderr, "%lu Manager::on_key_release Unhalded key event: %x\n",
            xkey.time, xkey.keycode);
}

Window* Manager::manage(::Window child, const XWindowAttributes& attrs,
                        bool fresh)
{
    if (fresh) {
        note_started(child); // also a window that is not framed
    }
    std::set<Atom> properties;
    Window::get_properties(child, properties);

    if (properties.count(tiny::display->_NET_WM_WINDOW_TYPE)) {
        switch (Window::get_net_wm_type(child)) {
            case Window::WMType::DOCK:
                track_dock(child);
                return nullptr;
            case Window::WMType::DESKTOP:
                wm_desktops.insert(child);
                XLowerWindow(display, child);
                return nullptr; // it is not framed, but it stays at the bottom
            case Window::WMType::SPLASH:
                return nullptr; // do not manage this window type
            case Window::WMType::POPUP:
                // the client knows where it belongs: no frame, no focus, no
                // place in the dock and Alt+Tab, but always above
                wm_popups.insert(child);
                XRaiseWindow(display, child);
                return nullptr;
            default:
                break;
        }
    }

    // A window that was there stays on its monitor. One that was just mapped
    // and has no position (0, 0) opens where the pointer is; a window without
    // a wish for a position is centered in the work area of its monitor.
    size_t at =
            monitor_of(monitors, {attrs.x, attrs.y, attrs.width, attrs.height});
    if (fresh && attrs.x == 0 && attrs.y == 0) {
        XSizeHints hints = {};
        long supplied = 0;
        const bool wished =
                XGetWMNormalHints(display, child, &hints, &supplied) != 0 &&
                (hints.flags & (USPosition | PPosition)) != 0;
        if (!wished) {
            at = pointer_monitor();
        }
    }
    const tiny::Rect area = at < work_areas.size() ? work_areas[at] : work_area;

    Window* window = nullptr;
    unsigned long functions;
    unsigned long decorations;
    if (Window::get_motif_hints(child, functions, decorations) &&
        !decorations) {
        window = Window::create(root, child, attrs, functions, area);
    } else {
        window = Client::create(root, child, attrs, functions, decorations,
                                area, fresh, &wm_icons);
    }
    window->set_area_finder(
            [this](const tiny::Rect& frame) { return areas_at(frame); });

    // the client survives a crash of the manager
    XAddToSaveSet(display, child);

    wm_windows[child] = window;
    wm_tops.push_back(window);
    wm_recent.add_last(window); // the oldest, until it is focused
    window->publish_desktop();
    window->publish_allowed_actions();
    window->apply_initial_state();
    restack_layers(); // it may be above or below from the start
    publish_clients();
    set_application_icon(window);
    if (is_dialog(window)) { // it has no place of its own in the dock
        center_over(window, parent_of(window));
        window->raise();
    } else if (!window->skip_taskbar()) {
        wm_dock.add(window);
    }
    connect_window(window);
    return window;
}

void Manager::unmanage(::Window child, bool alive, bool reframing)
{
    const auto it = wm_windows.find(child);
    if (it == wm_windows.end()) {
        return;
    }
    Window* window = it->second;
    if (wm_switcher.contains(window)) {
        close_switcher(false); // it lists windows that are gone
    }
    if (asked == window) {
        close_unresponsive_dialog();
    }
    if (dragged == window) {
        stop_move_resize(false); // it is gone, or comes back in a new frame
    }
    wm_window_menu.forget(window);

    Window* parent = parent_of(window);
    // the dialogs go with the window they belong to
    const std::vector<Window*> dialogs = transients_of(window);
    if (active == window && parent && !parent->get_minimized()) {
        wm_tops.remove(window);
        wm_recent.remove(window);
        wm_windows.erase(it);
        active = nullptr;
        focus_window(parent); // back to the window the dialog belonged to
    } else if (active == window) {
        // a minimized window is not brought back by the closing of another
        Window* previous = previous_shown(window);
        if (previous) {
            focus_window(previous);
        }
    }
    if (active == window) {
        active = nullptr;
    }
    wm_tops.remove(window);
    wm_recent.remove(window);
    wm_dock.remove(window);
    if (alive) {
        window->withdraw();
        XRemoveFromSaveSet(display, child);
    }
    delete window;
    wm_windows.erase(child);
    publish_clients();
    update_dock_visibility(); // a covering window is gone
    // an unmap comes before the destroy, so a withdrawn parent is the same
    for (Window* dialog : dialogs) {
        if (!reframing) {
            dialog->ask_to_close(); // never kill the client of a dialog
        }
    }
}

void Manager::release_windows()
{
    close_switcher(false);
    active = nullptr; // nothing is refocused on the way
    while (!wm_windows.empty()) {
        const ::Window child = wm_windows.begin()->first;
        Window* window = wm_windows.begin()->second;
        wm_tops.remove(window);
        wm_recent.remove(window);
        wm_dock.remove(window);
        window->withdraw(); // the next manager starts from the client's word
        delete window;      // gives the client back to the root
        wm_windows.erase(child);
        XRemoveFromSaveSet(display, child);
        XMapWindow(display, child); // whoever comes next finds it shown
    }
    XSetInputFocus(display, PointerRoot, RevertToPointerRoot, CurrentTime);
    XSync(display, False);
}

void Manager::track_dock(::Window dock)
{
    XSelectInput(display, dock, PropertyChangeMask);
    wm_docks[dock] = read_struts(dock);
    update_work_area();
}

void Manager::untrack_dock(::Window dock)
{
    if (wm_docks.erase(dock)) {
        update_work_area();
    }
}

void Manager::publish_panel_strut()
{
    // like any panel: the others can see what is reserved
    const Struts strut = panel_strut();
    const tiny::Rect& primary = monitors[choice.primary].area;
    // top_start_x, top_end_x: the panel spans the width of its monitor
    const long data[12] = {strut.left, strut.right,
                           strut.top,  strut.bottom,
                           0,          0,
                           0,          0,
                           primary.x,  primary.x + primary.width - 1L,
                           0,          0};
    XChangeProperty(display, wm_panel.get_window(),
                    tiny::get_display()._NET_WM_STRUT_PARTIAL, XA_CARDINAL, 32,
                    PropModeReplace,
                    reinterpret_cast<const unsigned char*>(data), 12);
}

Struts Manager::panel_strut() const
{
    // measured from the top of the screen, not of the monitor
    Struts strut;
    strut.top = monitors[choice.primary].area.y + wm_panel.get_height();
    const tiny::Rect& primary = monitors[choice.primary].area;
    strut.top_span = {primary.x, primary.x + primary.width - 1};
    return strut;
}

void Manager::update_work_area()
{
    // screen_width and screen_height are the cached size of the root window;
    // on_root_configure() refreshes them before it calls this
    std::vector<Struts> docks;
    docks.reserve(wm_docks.size() + 1);
    for (const auto& dock : wm_docks) {
        docks.push_back(dock.second);
    }
    std::vector<tiny::Rect> areas;
    areas.reserve(monitors.size());
    for (size_t i = 0; i < monitors.size(); ++i) {
        std::vector<Struts> reserved = docks;
        if (i == choice.primary) {
            // our own panel is a dock like the others, on its monitor only
            reserved.push_back(panel_strut());
        }
        areas.push_back(compute_monitor_area(monitors[i].area, screen_width,
                                             screen_height, reserved));
    }
    const auto same = [](const tiny::Rect& a, const tiny::Rect& b) {
        return a.x == b.x && a.y == b.y && a.width == b.width &&
               a.height == b.height;
    };
    if (areas.size() == work_areas.size() &&
        std::equal(areas.begin(), areas.end(), work_areas.begin(), same)) {
        return;
    }
    work_areas = areas;
    const tiny::Rect area = areas[choice.primary];
    work_area = area;

    // the area of the monitor with the panel, where programs put their windows
    const long data[4] = {area.x, area.y, area.width, area.height};
    XChangeProperty(display, root, tiny::get_display()._NET_WORKAREA,
                    XA_CARDINAL, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(data), 4);
    for (const auto& window : wm_windows) {
        window.second->refresh_areas();
    }
}

void Manager::on_property_notify(const XPropertyEvent& e)
{
    const tiny::Display& dsp = tiny::get_display();
    const auto dock = wm_docks.find(e.window);
    if (dock == wm_docks.end() ||
        (e.atom != dsp._NET_WM_STRUT && e.atom != dsp._NET_WM_STRUT_PARTIAL)) {
        return;
    }
    dock->second = read_struts(e.window);
    update_work_area();
}

void Manager::on_unmap_notify(const XUnmapEvent& e)
{
    untrack_dock(e.window); // a hidden dock reserves nothing
    wm_desktops.erase(e.window);
    wm_popups.erase(e.window); // it is raised again when it is shown
    // TODO: could be append to signal handlers on wm_window.window
    if (e.window == reframed.window && e.serial >= reframed.first &&
        e.serial < reframed.last) {
        return; // unmapped by the change of the frame
    }
    const auto it = wm_windows.find(e.window);
    if (it == wm_windows.end() || it->second->consume_unmap()) {
        return; // unknown, or hidden by the manager itself
    }
    unmanage(e.window, true);
}

void Manager::on_selection_clear(const XSelectionClearEvent& e)
{
    if (wm_tray && wm_tray->is_lost_by(e)) { // the programs dock there
        wm_tray.reset();
        return;
    }
    if (wm_xsettings && wm_xsettings->is_lost_by(e)) { // another daemon
        wm_xsettings.reset();
        return;
    }
    if (selection && selection->is_lost_by(e)) {
        tiny::error("Another window manager takes over, leaving");
        running = false;
    }
}

void Manager::on_destroy_notify(const XDestroyWindowEvent& e)
{
    if (e.window == monitor_numbers_owner) { // the settings were closed
        monitor_numbers_owner = None;
        hide_monitor_numbers();
    }
    untrack_dock(e.window);
    wm_desktops.erase(e.window);
    wm_popups.erase(e.window);
    unmanage(e.window, false);
}

void Manager::on_map_request(const XMapRequestEvent& e)
{
    XWindowAttributes attrs;
    XGetWindowAttributes(display, e.window, &attrs);
    if (attrs.map_state == IsViewable) {
        return;
    }
    if (attrs.override_redirect) {
        return; // menu, special tools (idesk) and so on
    }

    if (wm_tray && wm_tray->has_icon(e.window)) {
        return; // an icon of the tray is not a window of the desktop
    }

    const auto known = wm_windows.find(e.window);
    if (known != wm_windows.end()) { // a minimized client shows itself
        focus_window(known->second);
        return;
    }

    Window* window = manage(e.window, attrs);
    XMapWindow(display, e.window);
    if (!window) { // the type of the window is not managed
        return;
    }
    if (may_take_focus(window)) {
        window->set_focus();
    } else {
        window->set_demands_attention(true);  // the user decides
        window->stack_under(active->frame()); // it does not cover the user
    }
}

bool Manager::may_take_focus(const Window* window) const
{
    if (!active || active->get_minimized() || parent_of(window) == active) {
        return true; // nothing to steal, or a dialog of the window in use
    }
    unsigned long time = 0;
    const bool has_time = Window::get_user_time(window->get_child(), time);
    return takes_focus(has_time, time, has_user_time, last_user_time);
}

bool Manager::may_activate(const Window* window, unsigned long time) const
{
    if (is_permitted(window)) {
        return true; // the user has just clicked on its notification
    }
    if (!active || active->get_minimized() || window == active ||
        parent_of(window) == active) {
        return true; // nothing to steal
    }
    // an application has to tell the time of the action of the user
    return takes_focus(true, time, has_user_time, last_user_time);
}

bool Manager::is_permitted(const Window* window) const
{
    return std::any_of(activation_permit.begin(), activation_permit.end(),
                       [window](const std::string& name) {
                           return of_application(
                                   name, window->get_app_id(),
                                   window->get_wm_class(),
                                   window->get_wm_class_instance());
                       });
}

bool Manager::raise_application(const Notification& note)
{
    const std::vector<Window*> windows = recent_windows();
    const auto at = std::find_if(
            windows.begin(), windows.end(), [&note](const Window* window) {
                return note.is_of_application(window->get_app_id(),
                                              window->get_wm_class(),
                                              window->get_wm_class_instance());
            });
    Window* const found = at == windows.end() ? nullptr : *at;
    if (found == nullptr) {
        return false;
    }
    // the program does not know the time of the click, so its own request
    // would look old; it is the shell that tells that the user wants it
    constexpr std::chrono::seconds permit_time{2};
    timers.cancel(permit_timer);
    activation_permit = note.application_names();
    permit_timer = timers.after(permit_time, [this] {
        permit_timer = 0;
        activation_permit.clear();
    });
    focus_window(found);
    return true;
}

void Manager::pick_notification(NotificationCenter& center, uint32_t id)
{
    // the window comes back before the program is asked, so the program
    // finds it where the user looks
    if (const auto* entry = center.store().find(id)) {
        const Notification& note = entry->notification;
        const bool has_default = std::any_of(
                note.actions.begin(), note.actions.end(),
                [](const NotificationAction& action) {
                    return action.key == NotificationCenter::default_action;
                });
        // A program that has a default action may run without a window and
        // shows it itself. The desktop file is the word of the program: the
        // worst a lie does is to start an installed program the user clicked.
        if (!raise_application(note) && !has_default &&
            !note.desktop_entry.empty()) {
            launch_application(
                    std::string(without_desktop_suffix(note.desktop_entry)) +
                    ".desktop");
        }
    }
    // a notification that is gone meanwhile is only dismissed
    if (!center.invoke(id, NotificationCenter::default_action,
                       make_startup_id())) {
        center.store().close(id, CloseReason::Dismissed);
    }
}

void Manager::on_window_user_time(const Window* window)
{
    if (window != active) {
        return; // only the window in use tells the time of the user
    }
    note_user_time(window);
}

void Manager::note_user_time(const Window* window)
{
    unsigned long time = 0;
    if (Window::get_user_time(window->get_child(), time) && time != 0 &&
        takes_focus(true, time, has_user_time, last_user_time)) {
        last_user_time = time;
        has_user_time = true;
    }
}

void Manager::on_configure_request(const XConfigureRequestEvent& e)
{
    const auto it = wm_windows.find(e.window);
    if (it != wm_windows.end()) {
        it->second->configure_request(e); // the frame moves with the client
        return;
    }

    XWindowChanges ch;
    ch.x = e.x;
    ch.y = e.y;
    ch.width = e.width;
    ch.height = e.height;
    ch.border_width = e.border_width;
    ch.sibling = e.above;
    ch.stack_mode = e.detail;

    XConfigureWindow(display, e.window, static_cast<unsigned int>(e.value_mask),
                     &ch);
}

int Manager::on_error(::Display* display, XErrorEvent* error)
{
    // A client can be gone while the manager reads its properties or moves
    // it: that is a race, not a fault.
    if (error->error_code == BadWindow || error->error_code == BadDrawable) {
        return 0;
    }
    char buffer[255];
    XGetErrorText(display, error->error_code, buffer, 255);
    tiny::error("XError %s (%d) opcode %d/%d on res %lx", buffer,
                error->error_code, error->request_code, error->minor_code,
                error->resourceid);
    return 0;
}

} // namespace tiny::wm
