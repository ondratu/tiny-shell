#pragma once

#include <sys/types.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <list>
#include <string>
#include <utility>
#include <vector>

#include "display_power.h"
#include "fd_watch.h"
#include "object.h"
#include "timers.h"
#include "wm/window.h"
#include "wm/recent_list.h"
#include "wm/clock_label.h"
#include "wm/keyboard_indicator.h"
#include "wm/idle_inhibitor.h"
#include "wm/portal_settings.h"
#include "wm/notification_center.h"
#include "wm/notification_dialog.h"
#include "wm/notification_view.h"
#include "wm/idle_lock.h"
#include "wm/idle_time.h"
#include "wm/screen_blank.h"
#include "wm/lock_guard.h"
#include "wm/panel.h"
#include "wm/action_registry.h"
#include "wm/key_bindings.h"
#include "wm/config.h"
#include "wm/launcher.h"
#include "wm/monitor_label.h"
#include "wm/osd.h"
#include "wm/monitors.h"
#include "wm/startup.h"
#include "wm/run_dialog.h"
#include "wm/switcher.h"
#include "wm/session_dialog.h"
#include "wm/session_end.h"
#include "wm/sleep_request.h"
#include "wm/power_control.h"
#include "wm/status_area.h"
#include "wm/unresponsive_dialog.h"
#include "wm/symbolic_icons.h"
#include "wm/dock.h"
#include "wm/dock_mode.h"
#include "wm/dock_reveal.h"
#include "wm/hot_corner.h"
#include "wm/window_menu.h"
#include "wm/selection.h"
#include "wm/tray.h"
#include "wm/xsettings.h"
#include "wm/work_area.h"

namespace tiny::wm {

class Manager : public tiny::Object {
  public:
    Manager(::Display* display, ::Window root);

    ~Manager() override;

    void main_loop();

    //! What SIGHUP (and `tiny-shell --reload`) does: the settings are read
    //! again. Without it SIGHUP ends the shell like SIGTERM.
    void set_reload(std::function<void()> handler)
    {
        reload = std::move(handler);
    }

    //! The manager ends when another one takes this selection (`--replace`)
    void set_selection(const Selection* owned) { selection = owned; }

    //! Commands of Restart and Shutdown in the main menu; an empty one keeps
    //! the current command
    void set_power_commands(const std::string& restart,
                            const std::string& shutdown);

    //! Commands of Suspend and Hibernate in the main menu; an empty one takes
    //! the item off the menu. The screen is locked before the command runs.
    void set_sleep_commands(std::string suspend, std::string hibernate);

    //! The power actions whose command the settings name; the others are done
    //! by the power control when it offers them
    void set_named_power_commands(std::set<PowerAction> named);

    //! Lock the screen before a sleep that the main menu did not start
    //! (`[lock] before_sleep`, needs logind)
    void set_lock_before_sleep(bool lock);

    /**
     * @short logind: the lock before a sleep, the lock that `loginctl
     * lock-session` asks for, and the items of the main menu that stop or
     * pause the computer. Null for none.
     */
    void set_power_control(std::unique_ptr<PowerControl> control);

    /**
     * @short The status icons of applications, shown with the system tray
     * (`set_system_tray()`). Null for none.
     */
    void set_status_area(std::unique_ptr<StatusArea> area);

    /**
     * @short The programs that ask to keep the display on. Null for none.
     *
     * While they do, the idle time of the X server is reset every now and then,
     * so the display stays on and nothing locks the screen when idle. A screen
     * that is dark or locked already is left as it is. The countdown starts
     * again when the last of them lets go.
     */
    void set_idle_inhibitor(std::unique_ptr<IdleInhibitor> inhibitor);

    /**
     * @short The portal that tells the applications the dark or light look
     * (`color-scheme`). Null for none. It is told every change of the variant
     * of the theme, and the manager starts with the variant that is in use.
     */
    void set_portal_settings(std::unique_ptr<PortalSettings> portal);

    /**
     * @short The notifications of programs: their popups in the corner of the
     * screen, and their count in the panel (next to the clock) that opens the
     * list.
     *
     * The shell works without it, and a program's notification is then shown
     * by nobody. The panel must be realized to show the count.
     */
    void set_notification_center(std::unique_ptr<NotificationCenter> center);

    //! The popups, and the count in the panel (null without a panel); for
    //! the tests
    const NotificationToasts& get_notification_toasts() const
    {
        return wm_toasts;
    }
    const NotificationCounter* get_notification_counter() const
    {
        return wm_notifications.get();
    }
    //! The dialog with the notifications and the calendar (null before the
    //! first opening)
    const NotificationDialog* get_notification_dialog() const
    {
        return notification_dialog.get();
    }

    //! The status icons, null without them
    const StatusArea* get_status_area() const { return status_area.get(); }

    //! Ask before the logout, the restart and the shutdown (`[session]
    //! confirm`); the applications are asked to close either way
    void set_session_confirm(bool ask) { session_confirm = ask; }

    //! The terminal of the applications that need one, e.g. `{"xterm", "-e"}`;
    //! the Terminal item of the main menu starts it without a trailing `-e`
    //! or `--`
    void set_terminal(std::vector<std::string> command)
    {
        terminal_program = command;
        // the option that takes a command (`-e`, `--`) is left out
        if (terminal_program.size() > 1 && (terminal_program.back() == "-e" ||
                                            terminal_program.back() == "--")) {
            terminal_program.pop_back();
        }
        wm_launcher.set_terminal(std::move(command));
    }

    //! The program of the About item (`tiny-about` is searched in PATH by
    //! default)
    void set_about_command(std::string command)
    {
        about_command = std::move(command);
    }

    //! The command that locks the screen (`tiny-lock`, searched in PATH by
    //! default). Super + L, the Lock Screen item and the action "lock" run it,
    //! and the manager starts it again if it dies without unlocking.
    void set_lock_command(std::string command)
    {
        lock_command = std::move(command);
    }

    /**
     * Lock the screen this long after the display is switched off
     * (`[lock] delay`); zero is at once, less than zero is never. The display
     * goes off after `[display] off_after` (see `set_display_off()`, or the
     * time the X server has when that is not set); when it never goes off the
     * delay counts from the last input, and zero then locks nothing. Without
     * the counter of the idle time in the X server nothing is locked and a
     * message says so, once.
     */
    void set_lock_delay(std::chrono::minutes delay);

    /**
     * Switch the display off after this long without input
     * (`[display] off_after`); zero keeps it on, less than zero leaves the
     * X server as it is (and puts back what it had if the shell has changed
     * it). The X server counts the time for DPMS; the shell covers the screen
     * with a black window at the same time, for the servers where DPMS does
     * nothing (see `set_dpms()`). Without DPMS in the server a message says so,
     * once.
     */
    void set_display_off(std::chrono::minutes after);

    /**
     * Whether the shell sets the time of DPMS in the X server (`[display]
     * dpms`, yes by default). With no, DPMS is left as it is (and put back if
     * the shell has changed it), and only the black window of the shell turns
     * the display off: for the drivers where DPMS does nothing or hangs the
     * machine. Call it before `set_display_off()`.
     */
    void set_dpms(bool use);

    //! The program of the Settings item of the main menu (`tiny-settings`
    //! is searched in PATH by default)
    void set_settings_command(std::string command)
    {
        settings_command = std::move(command);
    }

    /**
     * @short The program that draws the wallpaper, with its arguments.
     *
     * It is started now and each time the screen changes its size
     * (`tiny-wallpaper`; it reads the size itself). An empty command means no
     * wallpaper: the root window has the color of the theme, which changes
     * with the variant of the theme. The picture does not.
     *
     * With `follows_theme` (the wallpaper is the default one of the style)
     * the program is started again when the variant changes, with
     * `--style dark` or `--style light`.
     */
    void set_wallpaper_command(std::vector<std::string> command,
                               bool follows_theme = false);

    /**
     * @short Show the date and the time in the panel, where
     * `set_clock_position()` says.
     *
     * `format` is for `strftime()`; empty removes the clock. The clock is
     * updated by a timer at the start of every minute.
     */
    void set_clock_format(const std::string& format);

    //! `[panel] clock_position`: the clock is in the middle of the panel (the
    //! default), at the left or at the right
    void set_clock_position(ClockPosition position);

    //! `[panel] week_start`: the first column of the calendar that a click on
    //! the clock opens
    void set_week_start(WeekStart start);

    //! `[panel] notifications`: when the count of the notifications is in the
    //! panel
    void set_notification_count(NotificationCount count);

    //! The file where the state of the shell is kept between runs ("Do Not
    //! Disturb"); the state in it is taken now. Empty: nothing is kept.
    void set_state_file(std::string file);

    /**
     * @short Show the layout of the keyboard in the panel, next to the status
     * widgets; a click opens the menu of the layouts.
     *
     * Without XKB there is nothing to show.
     */
    void set_keyboard_indicator(bool enable);

    /**
     * @short Become the system tray: the icons of the programs go to the
     * panel, the farthest of its widgets from the right edge.
     *
     * When another tray runs, there is no tray here (and a message).
     * The tray is gone when another one takes the selection.
     */
    void set_system_tray(bool enable);

    //! Show the button Applications with the menu of the applications in
    //! groups next to the main menu (see `Panel::set_applications_menu()`)
    void set_applications_menu(bool enable);

    /**
     * Tell the programs the look through the selection `_XSETTINGS_Sn`
     * (XSETTINGS): `make` gives the settings for a variant of the theme and is
     * asked again when the variant changes. Nothing is published when `enable`
     * is false, or when another manager of settings runs (it is not replaced).
     * `variant` is the one the settings are made for, the one of the theme
     * when not given: a reload that changes the theme too gives the new one
     * first, so `set_variant()` after it finds the settings published and the
     * programs are told once.
     */
    void
    set_xsettings(bool enable,
                  std::function<std::vector<XSetting>(Variant)> make = nullptr,
                  std::optional<Variant> variant = std::nullopt);

    //! The manager of the settings, null when there is none
    const XSettings* get_xsettings() const { return wm_xsettings.get(); }

    //! The icons of the tray, null when there is no tray
    const Tray* get_tray() const { return wm_tray.get(); }

    /**
     * @short When the dock is shown, see `DockMode`.
     *
     * With `AutoHide` the dock is hidden while the active window covers it,
     * and shown again, also over a full screen window, when the pointer
     * reaches the bottom edge of the screen (until it leaves the dock and the
     * edge).
     */
    void set_dock_mode(DockMode mode);

    DockMode get_dock_mode() const { return dock_mode; }

    /**
     * @short What the pointer in the top left corner of the screen does.
     *
     * "" is nothing, else the name of an action (`show-desktop`). The corner
     * is the one of the monitor of the panel.
     */
    void set_hot_corner(const std::string& action);

    /**
     * @short The favorite applications of the dock, the ids of desktop files.
     *
     * Their icons stay in the dock when they do not run. An id that is not an
     * installed application is kept but not shown. `changed` is called with
     * the whole list when the user adds or removes a favorite (to save it).
     */
    void set_favorites(
            std::vector<std::string> ids,
            std::function<void(const std::vector<std::string>&)> changed = {});

    //! The panel, for the widgets of the plugins
    Panel& get_panel() { return wm_panel; }
    Dock& get_dock() { return wm_dock; }

    /**
     * @short Show the on-screen display at the bottom of the monitor of the
     * panel, above the dock, for `time`.
     *
     * It stays over the windows while it is shown.
     */
    void show_osd(const OsdContent& content, std::chrono::milliseconds time);

    //! Take the on-screen display away now
    void hide_osd() { wm_osd.hide(); }

    //! Whether the computer can suspend or hibernate (`tiny.can_sleep`)
    bool can_sleep(PowerAction action) const { return can_do(action); }

    /**
     * @short Suspend or hibernate for a plugin (`tiny.sleep`): the screen is
     * locked first, like with the item of the main menu.
     *
     * False when it did not start (see `sleep_computer`).
     */
    bool sleep_for_plugin(PowerAction action);

    //! The special keys that the plugins take (the volume, the brightness)
    KeyBindings& get_key_bindings() { return key_bindings; }

    const Osd& get_osd() const { return wm_osd; }

    //! The symbolic icons that the shell draws (and the plugins)
    SymbolicIcons& get_icons() { return wm_icons; }

    //! Timers of the main loop (a clock, delays); they run in the loop, so
    //! the functions must be short
    tiny::Timers& get_timers() { return timers; }

    //! The descriptors the loop waits for besides the display (a program that
    //! a plugin runs, for example)
    tiny::FdWatch& get_fd_watch() { return watches; }

    /**
     * @short What the menus and the keys ask for, by name.
     *
     * The manager registers "about", "settings", "applications", "launcher",
     * "run-dialog", "terminal", "force-quit", "restart", "shutdown", "logout",
     * "next-window", "prev-window", "theme-dark", "theme-light",
     * "theme-toggle"; more can be added (a script, the key bindings).
     */
    ActionRegistry& get_actions() { return actions; }

    //! Change the colors of the shell and repaint what is shown
    void set_variant(Variant variant);

    //! The look of the panel and of the dock (`Auto` follows the variant)
    void set_looks(Look panel_look, Look dock_look, Look launcher_look);

    //! The height of the bar of the dock: see `Dock::set_bar`
    void set_dock_bar(DockBar bar);

    //! What a click on the icon of the focused window does: see
    //! `Dock::set_click`
    void set_dock_click(DockClick click);

    //! The icon in the dock that hides all the windows and brings them back
    //! (the same as Super + D), or no icon
    void set_dock_show_desktop(bool show);

    /**
     * @short Which monitors the shell uses, see `[monitors]` of the
     * configuration.
     *
     * `primary` is the monitor of the panel, the dock, the launcher and the
     * dialogs: a number as the monitor is numbered (from the left, then from
     * the top), the name of an output, or "auto" (the primary monitor of
     * RandR). `secondary` is the other one that the placement refers to
     * ("auto": the first one that is not the primary). The placement runs
     * `xrandr` to put the secondary monitor on one side of the primary one;
     * `Keep` leaves the layout as it is.
     */
    void set_monitors(const std::string& primary, const std::string& secondary,
                      Placement where);

    //! Show the number of every monitor in its corner (until they are hidden)
    void show_monitor_numbers();

    //! Hide the numbers of the monitors
    void hide_monitor_numbers();

    const MonitorLabels& get_monitor_labels() const { return monitor_labels; }

    //! The monitors, numbered from the left to the right
    const Monitors& get_monitors() const { return monitors; }

    //! The monitor of the panel and the dock (an index of `get_monitors()`)
    size_t get_primary_monitor() const { return choice.primary; }

    //! The work area of each monitor, in the order of `get_monitors()`
    const std::vector<tiny::Rect>& get_work_areas() const { return work_areas; }

  private:
    void set_events();
    //! The actions of the menus and the keys
    void register_actions();

    //! SIGTERM and SIGINT end the main loop like the logout does, SIGHUP
    //! calls `reload`
    void catch_quit_signals();

    void release_quit_signals();

    //! Block until an event is queued; false when a signal or a timer asks to
    //! quit (the events that are queued then are not handled)
    bool wait_for_event();

    //! Milliseconds to the next ping, its deadline or the question to the
    //! user, -1 when nothing waits
    int ping_timeout_ms() const;

    //! Milliseconds the loop may sleep: the pings and the timers
    int next_timeout_ms() const;

    /**
     * @short The shell starts an application that tells when it has started
     * (`StartupNotify`): the id for `DESKTOP_STARTUP_ID`.
     *
     * The "busy" cursor shows until its first window comes, the application
     * (or the launcher) says it is done, or `StartupNotification::timeout`.
     */
    std::string begin_startup(const xdg::Application& app);

    //! A new id of a startup (see `begin_startup`), with the last time of the
    //! user; the program a window is shown for uses it to take the focus
    std::string make_startup_id();

    //! A window came: the application it belongs to has started
    void note_started(::Window child);

    //! Drop the sequences that took too long
    void check_startup();

  public:
    //! Start the program of a desktop file id (the tests replace it)
    std::function<bool(const std::string&)> launch_application =
            [this](const std::string& id) { return wm_launcher.launch(id); };

    /**
     * Make the cursors again, after a change of the cursor theme: the one of the
     * root window, the arrow and the busy one. The cursors on the frames of
     * the windows are made with them, so the windows that exist keep theirs.
     */
    void refresh_cursors();

  private:
    //! The cursor of the root window is the "busy" one while something starts
    void update_busy_cursor();

    //! Ping the windows, mark those that did not answer in time and ask the
    //! user about the ones that do not respond for long
    void check_pings();

    //! Show the dialog for a window that does not respond
    void ask_to_quit(Window* window);

    //! Ask about the window that waits the longest, if it is still worth it
    void ask_next();

    //! Hide the dialog; the window answered, is gone or the user chose
    void close_unresponsive_dialog();

    //! Publish `_NET_SUPPORTED` and the window that proves the manager runs
    void set_supported();

    //! The one desktop: `_NET_NUMBER_OF_DESKTOPS`, `_NET_CURRENT_DESKTOP`,
    //! `_NET_DESKTOP_NAMES`,
    //! `_NET_DESKTOP_GEOMETRY` and `_NET_DESKTOP_VIEWPORT`
    void publish_desktops();

    /**
     * @short `_NET_SHOWING_DESKTOP`: hide all the windows to see the desktop,
     * or bring back the ones that were hidden.
     *
     * Windows that were minimized before stay minimized. Focusing a window
     * (a new one, the dock, Alt + Tab) ends the mode and brings the others
     * back, too.
     *
     * Returns how many windows were hidden or brought back.
     */
    size_t show_desktop(bool show);

    //! The action "show-desktop": the same with the toggle and a message
    void toggle_desktop();

    //! Over the windows again: the strip that shows the dock and the corner
    void raise_pointer_strips();

    //! `_NET_WM_FULLSCREEN_MONITORS`: the fullscreen window covers the
    //! monitors that the message names
    void set_fullscreen_monitors(Window* window, const XClientMessageEvent& e);

    //! `_NET_RESTACK_WINDOW`: put the window over or under a sibling, or
    //! on top or at the bottom when there is none
    void restack_window(Window* window, const XClientMessageEvent& e);

    //! Write `_NET_SHOWING_DESKTOP` on the root window
    void publish_showing_desktop();

    //! An application starts: its icon in the dock says so until its window
    //! comes (see `Dock::start_feedback`)
    void start_feedback(const std::string& app_id);

    //! The timer of the dots of the applications that start
    void step_feedback();

    //! What the icon of the dock for the desktop shows
    DockExtra desktop_look() const;

    //! Remove what `set_supported` and `publish_clients` put on the root
    void clear_published();

    //! Publish `_NET_CLIENT_LIST` and `_NET_ACTIVE_WINDOW`
    void publish_clients();

    //! `_NET_CLIENT_LIST_STACKING`, the lowest window first
    void publish_stacking();

    //! Windows that are above or below keep their layer (publish after)
    void restack_layers();

    //! `_NET_REQUEST_FRAME_EXTENTS`: tell a window that is not managed yet
    void request_frame_extents(::Window child);

    //! Requests of the clients to the root window (`_NET_ACTIVE_WINDOW`...)
    bool on_root_message(const XClientMessageEvent& e);

    bool is_super(unsigned int keycode) const;

    bool is_alt(unsigned int keycode) const;

    //! Grab (or release) the keys of the shortcuts of the manager: Alt + Tab,
    //! Alt + F2, Super + L, Super + T, Super + D, Super, and Alt + ; on every
    //! key that makes a semicolon with no modifier in any group of the
    //! keyboard (the layout can have it on another key; a key that makes it
    //! only with Shift or AltGr is left alone). L, T and D are found as the
    //! Latin letters, so a keyboard with no Latin layout loaded has no Super +
    //! L, Super + T and Super + D. The keys of the last grab are released
    //! first, so it also follows a change of the layout.
    void grab_shortcuts(bool grab);

    //! The keyboard layout changed: the keys of the shortcuts are other ones
    void on_mapping_notify(XMappingEvent& e);

    bool is_semicolon(unsigned int keycode) const;

    //! Alt + Tab and Alt + ;: show the switcher and take the keyboard until
    //! Alt is released (when it is not held any more, switch at once)
    void open_switcher(bool windows, bool backwards);

    //! A key pressed while the switcher is shown
    void on_switcher_key(const XKeyEvent& xkey);

    //! Hide the switcher and give the keyboard back; `switch_now` focuses the
    //! window that was chosen, otherwise nothing changes
    void close_switcher(bool switch_now);

    //! The name under the icon of an application in the switcher
    std::string switcher_name(const Window& window);

    //! The icon of a window in a size for the switcher
    SwitcherCell switcher_icon(const Window& window, int size);

    //! Restore, focus and remember as active at once
    void focus_window(Window* window);

    //! `window` has the focus now: tell the dock and the root properties
    void remember_active(Window* window, const XEvent& e);

    //! Has the window an icon in the dock (and a place in Alt + Tab)
    bool is_listed(const Window* window) const;

    //! The listed windows, the one used last first
    std::vector<Window*> recent_windows() const;

    void activate_next_window();

    void activate_prev_window();

    //! The window used before `window` that is not minimized, null if none
    Window* previous_shown(const Window* window) const;

    //! The application of the window (the id, the icon) for the dock
    void set_application_icon(Window* window);

    //! Start the program of the wallpaper (nothing when there is none)
    void run_wallpaper();

    //! Repaint everything that is shown with the colors of the theme
    void restyle_widgets();

    //! Give the dock the favorites that are installed
    void update_favorites();

    //! Add the application to the favorites, or remove it when it is one
    void toggle_favorite(const std::string& id);

    //! A favorite was dragged to a place among the shown favorites
    void move_favorite(const std::string& id, size_t place);

    //! Start a command of the main menu (Restart, Shutdown) by the shell; an
    //! empty one does nothing. Returns the pid, -1 when nothing was started.
    pid_t run_system_command(const std::string& command);

    //! Run a command that ends or pauses the system and watch whether it fails
    void run_power_command(const std::string& title,
                           const std::string& command);
    //! Whether logind does the action: the settings name no command for it
    //! and logind says it can or can't
    bool logind_decides(PowerAction action) const;
    //! Whether the action can be asked for: logind or a command does it
    bool can_do(PowerAction action) const;
    const std::string& power_command(PowerAction action) const;
    //! Restart, shut down, suspend or hibernate, by logind or the command
    void do_power(PowerAction action, const std::string& title);
    //! The items Suspend and Hibernate of the main menu
    void update_sleep_items();
    //! Logout, restart and shutdown: see doc/session.md#ending-the-session
    void end_session(SessionKind kind);
    //! The user agreed (or did not answer): ask the windows to close
    void session_proceed();
    //! The user changed their mind
    void session_cancel();
    //! The windows are closed, or the user does not wait: end the session
    void session_finish();
    //! Finish the session when no application is open, else say which are
    void session_check_windows();
    //! The timer of the countdown and of the wait for the windows
    void session_tick();
    //! "... Anyway" ends the session at once, the other button asks the windows
    void session_proceed_or_finish();
    //! Whether the end of the session waits for the window: an application
    //! that can be asked to close, not a bar, the desktop or a tooltip
    static bool session_counts(const Window& window);
    //! The names of the applications that are still open, once each
    std::vector<std::string> session_open_applications();
    //! Return agrees and Escape cancels, while the question is shown
    void session_key(const XKeyEvent& e);
    //! Watch the command of `run_power_command()`: a failure is shown
    void session_watch_command();
    void session_release_keyboard();
    //! Stop the timer of the countdown or of the wait
    void session_stop_timer();
    //! Start one program of the main menu without a shell and without
    //! splitting; an empty one does nothing, a failure is reported on stderr
    void run_program(const std::vector<std::string>& argv);

    //! Lock the screen and watch the lock (see `LockGuard`)
    void lock_screen();
    //! See whether the lock has ended, without waiting for its watch
    void check_lock();
    //! Let go of the keyboard and the pointer, so the lock can have them
    void release_input();
    //! logind: the computer goes to sleep (true) or woke up
    void on_prepare_for_sleep(bool going);
    //! Whether the sleep may go on: the screen is locked, or can't be
    void check_sleep_delay();
    //! logind: lock the session (`loginctl lock-session`)
    void on_lock_request();
    //! What the lock of the screen does at the moment
    SleepRequest::Lock lock_state();
    //! Lock the screen and then suspend or hibernate
    //! False when it did not start: the computer can't, something else is
    //! going on, or the screen can't be locked
    bool sleep_computer(const std::string& title, PowerAction action);
    //! Look whether the screen is locked, then run the command or give up
    void check_sleep();
    //! Is there a window over the whole screen of a program that holds the
    //! keyboard, as a screen lock has?
    bool screen_locked();
    //! Whether another client holds the keyboard; the shell tries to grab it
    //! and lets it go, so it must not hold it itself
    bool keyboard_held();
    //! Look at the idle time and set the timer for the next look
    void check_idle_lock();
    void update_idle_lock();
    void check_screen_blank();
    void update_screen_blank();
    bool idle_counter(); //!< makes `idle_time`; false without the counter
    void apply_display_power(std::chrono::minutes after);
    bool idle_inhibited() const;
    //! Start or end keeping the display on
    void update_idle_inhibit();
    //! Reset the idle time, unless the screen is dark or locked
    void keep_display_awake();
    tiny::DisplayPower& power();

    void connect_window(Window* window);

    //! The managed window that `window` is a dialog of, null if it is none
    Window* parent_of(const Window* window) const;

    //! A dialog of a managed window (not a toolbar, menu and the like)
    bool is_dialog(const Window* window) const;

    //! Windows that are dialogs of `window`
    std::vector<Window*> transients_of(const Window* window) const;

    //! Modal dialogs that keep the focus away from `window`: its modal
    //! transients and the modal windows without a parent of its group
    //! (EWMH `_NET_WM_STATE_MODAL`)
    std::vector<Window*> modal_dialogs_of(const Window* window) const;

    //! Put a dialog in the middle of its parent, inside the work area
    void center_over(Window* dialog, const Window* parent);

    //! Frame (or not) and register a client; null for a type that is not managed
    //! `fresh`: the window was just mapped, so its position is a wish (a window
    //! that was there already is where it is)
    Window* manage(::Window child, const XWindowAttributes& attrs,
                   bool fresh = true);

    //! Forget a client; `alive` is false when it is gone already
    //! `reframing`: the window comes back at once, so its dialogs stay
    void unmanage(::Window child, bool alive, bool reframing = false);

    //! Give all the clients back to the root window, shown
    void release_windows();

    //! Remember the struts of a dock (a window that is not framed)
    void track_dock(::Window dock);

    //! Forget a dock that is gone or hidden
    void untrack_dock(::Window dock);

    //! The top edge taken by our own panel
    Struts panel_strut() const;

    //! Write `_NET_WM_STRUT_PARTIAL` of the panel
    void publish_panel_strut();

    //! Show the time and wait for the next minute
    void tick_clock();

    //! Compute the work area again; windows and _NET_WORKAREA follow it
    void update_work_area();

    //! The XEMBED tray and the status icons, as `[panel] system_tray` wants
    void make_xembed_tray();
    void show_status_area();

    //! Read the monitors and use them: the shell goes to the primary one, the
    //! windows to the monitors they are on. `force` does it also when the
    //! monitors are the same.
    void update_monitors(bool force = false);

    //! Put the panel, the dock and the dialogs on the primary monitor
    void arrange_shell();

    //! Whether the event of the window can put it over what has to stay on
    //! top (the numbers of the monitors, the on-screen display)
    bool changes_stacking(int type, ::Window window) const;

    //! Where the on-screen display goes: the work area of the monitor of the
    //! panel without the place of the dock
    tiny::Rect osd_area() const;
    //! Show the notifications as they are now, from the loop (many changes
    //! are one, and a click on a card is over by then)
    void refresh_notifications();
    //! The dialog with the notifications and the calendar under the middle of
    //! the panel
    void open_notification_dialog();
    //! Close the dialog and open it again, without the popups between
    void reopen_notification_dialog();
    //! "Do Not Disturb" on or off: the notifications, the bell and the file
    void set_notifications_quiet(bool quiet);
    void apply_notifications_quiet();

    //! The areas of the monitor that has most of the frame
    Window::MonitorAreas areas_at(const tiny::Rect& frame) const;

    //! The monitor with the pointer
    size_t pointer_monitor() const;

    //! The monitors changed (an event of RandR)
    void on_monitors_changed(const XEvent& e);

    //! Focus stealing prevention: may a window that was just mapped have it
    bool may_take_focus(const Window* window) const;

    //! May an application activate the window with a request of that time
    bool may_activate(const Window* window, unsigned long time) const;
    //! Bring the window of the program of a notification back and let the
    //! program raise its own windows for a while; false when it has none.
    bool raise_application(const Notification& note);
    /**
     * @short A click on a notification (a card or the list), of any age.
     *
     * The window of the program comes back, or the program is started when it
     * has no window and no default action to do it itself; then the program
     * is told the default action, with a token to show its window. Without
     * the program being asked (it is gone meanwhile) it is only dismissed.
     */
    void pick_notification(NotificationCenter& center, uint32_t id);
    bool is_permitted(const Window* window) const;

    //! Remember `_NET_WM_USER_TIME` of the window as the time of the user
    void note_user_time(const Window* window);

    //! Where the dock is (it is centered at the bottom of the screen)
    tiny::Rect dock_area() const;

    //! Show or hide the dock as its mode, the active window and the pointer
    //! want (see `DockMode`); cheap when nothing changed
    void update_dock_visibility();
    //! Hide the revealed dock after `dock_hide_delay` (later while it is busy)
    void arm_dock_hide();
    //! A menu of the dock is open or an icon is being dragged
    bool dock_busy();

    //! Add or remove the dock icon of the window, as its state wants
    void update_dock_entry(Window* window);

    /**
     * @short A client asks to be moved or resized (`_NET_WM_MOVERESIZE`).
     *
     * The manager grabs the pointer and drives the window until the button
     * is released. Nothing happens when no button is down (the client was
     * late) or the window may not be moved or resized that way.
     */
    void start_move_resize(Window* window, const XClientMessageEvent& e);

    /**
     * @short Move or resize a window with the pointer until a click (the
     * window menu).
     *
     * The window follows the pointer; a click of any of the three buttons
     * ends it and Escape puts the window back. A move needs no motion of the
     * pointer first, the window keeps its distance from it. A resize puts
     * the pointer on the bottom right corner of the window, which then
     * follows it. Nothing happens when the window
     * may not be moved or resized, or the pointer is held by something else.
     */
    void start_click_drag(Window* window, bool resize);

    //! May the pointer move (no edges) or resize the window by `edges`
    static bool may_drag(const Window& window, unsigned edges);

    /**
     * The first motion of a resize from the menu: the pointer is at the
     * corner when the warp worked. When it is not, the drag starts from
     * where the pointer is. False when the event only set the start.
     */
    bool check_warp(const XMotionEvent& motion);

    //! A click, a key or the end: finish (`cancel` false) or undo the drag
    void end_click_drag(bool cancel);

    //! Open the window menu of `window` at the pointer
    void open_window_menu(Window* window, int x_root, int y_root);

    //! The window menu of the active window, below its title bar
    void open_active_window_menu();

    //! An item of the window menu was chosen
    void run_window_menu_action(Window& window, WindowMenuAction action);

    //! Follow the pointer while a window is moved or resized
    void move_resize_to(int x_root, int y_root);

    //! Release the pointer; `finish` tells the window it is let go
    void stop_move_resize(bool finish = true);

    /* signal event handlers */

    //! The decorations came or went: the window needs another kind of frame
    void on_window_reframe(const Window* window);

    //! Manage the windows that asked for another frame again
    void reframe_windows();

    void reframe(::Window child);
    void on_window_user_time(const Window* window);
    void on_window_modal(const Window* dialog);
    void on_window_focus(Window* window, const XEvent& e);
    void on_window_minimize(Window* window);

    /* direct event handlers */
    void on_key_press(const XKeyEvent& xkey);

    void on_key_release(const XKeyEvent& xkey);

    void on_unmap_notify(const XUnmapEvent& e);

    void on_destroy_notify(const XDestroyWindowEvent& e);
    void on_selection_clear(const XSelectionClearEvent& e);

    void on_property_notify(const XPropertyEvent& e);
    void on_root_configure(const XConfigureEvent& e);

    void on_map_request(const XMapRequestEvent& e);

    void on_configure_request(const XConfigureRequestEvent& e);

    static int on_error(::Display* display, XErrorEvent* error);

    ::Display* display;
    ::Window root;
    XErrorHandler old_error_handler = nullptr;
    ::Window check_window = None; //!< `_NET_SUPPORTING_WM_CHECK`
    StartupNotification startup;  //!< the applications that are starting
    unsigned startup_serial = 0;  //!< makes the ids of the shell different
    Cursor arrow_cursor = None;   //!< of the root window
    Cursor busy_cursor = None;    //!< while an application starts
    bool cursor_busy = false;     //!< the root window has `busy_cursor`

    SymbolicIcons wm_icons{display, root, xdg::default_data_dirs()};
    Panel wm_panel;
    std::unique_ptr<ClockLabel> wm_clock; //!< null: no clock
    WeekStart week_start = WeekStart::Monday;
    NotificationCount notification_count = NotificationCount::Auto;
    //! "Do not disturb": the notifications come without popups
    bool notifications_quiet = false;
    std::string state_path; //!< where the state is kept, empty for nowhere
    bool reopening_dialog = false; //!< the popups wait for the dialog
    tiny::Timers::Id clock_timer = 0;
    std::unique_ptr<XkbGroups> xkb; //!< the layouts of the keyboard
    std::unique_ptr<KeyboardIndicator> wm_keyboard; //!< null: not shown
    std::unique_ptr<Tray> wm_tray;                  //!< null: no tray
    RunDialog wm_run;
    UnresponsiveDialog wm_unresponsive;
    SessionDialog wm_session;
    SessionEnd session;
    bool session_confirm = false;
    tiny::Timers::Id session_timer = 0;
    //! The watch of the command of the last restart or shutdown; it runs on
    //! when the user starts another end of the session
    tiny::Timers::Id session_watch_timer = 0;
    //! Keys are taken from this moment: the Return that picked the item of a
    //! menu may still repeat, and it must not answer the question
    SessionEnd::Clock::time_point session_keys_from;
    bool session_keyboard = false; //!< the question has the keyboard
    //! The command of the restart or the shutdown that runs, to see if it fails
    pid_t session_command_pid = -1;
    std::string session_command_line;
    std::string session_command_title; //!< what was asked, "Restart"
    //! How long a failure of the command is watched for: it ends the session
    //! of the user, or it fails at once (no right, no such program)
    static constexpr std::chrono::seconds session_command_wait{10};
    SessionEnd::Clock::time_point session_command_at;
    Window* asked = nullptr; //!< the window of the unresponsive dialog
    Launcher wm_launcher;
    Switcher wm_switcher;
    Dock wm_dock;
    WindowMenu wm_window_menu; //!< of the title bar, Alt + Space, a client
    DockReveal wm_dock_reveal{shell_theme.dock_reveal};
    DockMode dock_mode = DockMode::AutoHide;
    bool dock_revealed = false; //!< the pointer brought a hidden dock back
    tiny::Timers::Id dock_show_timer = 0; //!< the pointer rests at the edge
    tiny::Timers::Id dock_hide_timer = 0; //!< the pointer is off the dock
    HotCorner wm_hot_corner;
    std::string hot_corner_action; //!< "" is nothing

    Window* active = nullptr;
    Window* dragged = nullptr; //!< moved or resized by the manager
    unsigned drag_button = 0;  //!< its release ends the drag, 0: any
    bool drag_by_click =
            false; //!< a click ends the drag, see `start_click_drag`
    bool release_pending = false; //!< the release of the click that ended it
    bool check_anchor = false;    //!< the first motion tells if the warp worked
    unsigned click_edges = 0;     //!< of the click drag, 0: a move
    int drag_start_x = 0;         //!< where the pointer was (Escape goes back)
    int drag_start_y = 0;
    //! Is a pointer button held (a test replaces it)
    std::function<bool()> is_button_down;
    //! Is the pointer over the dock or the strip under it (a test replaces it)
    std::function<bool()> is_pointer_at_dock;
    struct GrabbedKey {
        KeyCode code = 0;
        unsigned int modifiers = 0;
    };
    std::vector<GrabbedKey> shortcut_keys;   //!< what `grab_shortcuts` holds
    KeyBindings key_bindings{display, root}; //!< the keys of the plugins
    std::vector<KeyCode> semicolons;         //!< the keys grabbed for Alt + ;
    bool switcher_grabbed = false; //!< the keyboard is ours for the switcher
    //! Is Alt held (a test replaces it)
    std::function<bool()> is_alt_down;
    bool showing_desktop = false; //!< see `show_desktop()`
    int desktop_icon = 0; //!< the icon in the dock that does it, 0 for none
    tiny::Timers::Id feedback_timer = 0;  //!< 0 while no application starts
    std::vector<::Window> desktop_hidden; //!< clients that it minimized
    unsigned long last_user_time = 0; //!< of the last user action we know of
    bool has_user_time = false;
    std::map<::Window, Struts> wm_docks; //!< struts of the docks of clients
    std::set<::Window> wm_desktops;      //!< windows of the DESKTOP type
    //! Windows of the popup types (menus, tooltips, notifications): above
    //! the others, never framed or focused
    std::set<::Window> wm_popups;
    tiny::Rect work_area = {0, 0, 0, 0}; //!< of the primary monitor
    std::vector<tiny::Rect> work_areas;  //!< of every monitor
    Monitors monitors;
    MonitorChoice choice;
    std::string primary_spec = "auto";
    std::string secondary_spec = "auto";
    Placement placement = Placement::Keep;
    std::vector<std::string> placement_asked; //!< the last xrandr we started
    //! The outputs that the placement moves, found once: a number names
    //! another monitor after the layout changes
    std::string placed_primary;
    std::string placed_secondary;
    std::optional<int> randr_base;         //!< RandR events, none: no RandR
    MonitorLabels monitor_labels;          //!< the numbers on the monitors
    ::Window monitor_numbers_owner = None; //!< shows them while it lives

    std::map<::Window, Window*> wm_windows;
    std::list<Window*> wm_tops;    //!< in the order they came
    RecentList<Window*> wm_recent; //!< in the order they were focused
    std::list<Window*> wm_pager;
    bool key_done = false;
    bool super_down = false; //!< Super is held and nothing cancelled it
    bool running;
    const Selection* selection = nullptr;
    std::vector<::Window> reframes; //!< windows that need another frame
    //! The unmaps of this window in the serials [first, last) are our own
    struct {
        ::Window window;
        unsigned long first = 0;
        unsigned long last = 0;
    } reframed = {None, 0, 0};

    tiny::Timers timers;
    Osd wm_osd{timers, &wm_icons}; //!< made at the first use
    tiny::FdWatch watches;
    ActionRegistry actions;

    std::vector<std::string> favorites; //!< ids of desktop files
    std::function<void(const std::vector<std::string>&)> favorites_changed;

    // until there is a configuration the commands are the systemd ones
    std::string settings_command = "tiny-settings";
    std::string about_command = "tiny-about";
    std::string lock_command = Config().lock_command;
    std::unique_ptr<LockGuard> lock_guard;
    std::unique_ptr<IdleTime> idle_time; //!< made with the first limit
    std::unique_ptr<IdleLock> idle_lock;
    tiny::Timers::Id idle_timer = 0;
    std::unique_ptr<ScreenBlank> screen_blank; //!< made when needed
    std::unique_ptr<IdleLock> blank_lock;      //!< when to cover the screen
    tiny::Timers::Id blank_timer = 0;
    std::chrono::minutes lock_delay{-1};  //!< [lock] delay, less than 0 never
    std::chrono::minutes display_off{-1}; //!< [display] off_after
    bool use_dpms = true;                 //!< [display] dpms
    std::unique_ptr<tiny::DisplayPower> display_power; //!< made when needed
    //! What the X server had before the shell changed it (the time, empty
    //! for DPMS off); "Unchanged" puts it back
    std::optional<std::optional<std::chrono::seconds>> display_power_before;
    tiny::Timers::Id lock_timer = 0;            //!< while the lock is watched
    std::vector<std::string> wallpaper_command; //!< empty: no wallpaper
    bool wallpaper_follows_theme = false;
    int screen_width = 0; //!< the root window, to see a change
    int screen_height = 0;
    std::string force_quit_program = "xkill";
    std::function<void()> reload;
    std::unique_ptr<XSettings> wm_xsettings;
    std::function<std::vector<XSetting>(Variant)> xsettings_source;
    std::vector<std::string> terminal_program = {"xterm"};
    std::string restart_command = Config().reboot_command;
    std::string shutdown_command = Config().poweroff_command;
    std::string suspend_command; //!< empty: no Suspend
    std::string hibernate_command;
    SleepRequest sleep_request; //!< waits for the lock
    tiny::Timers::Id sleep_timer = 0;
    std::string sleep_title; //!< of the request that waits
    PowerAction sleep_action = PowerAction::Suspend;
    std::set<PowerAction> named_commands;
    bool lock_before_sleep = true;
    SleepDelay sleep_delay; //!< a sleep that logind waits with
    tiny::Timers::Id delay_timer = 0;
    //! When the lock was asked for the last time
    std::optional<SleepDelay::Clock::time_point> lock_asked_at;
    //! A request of logind to lock that comes sooner after a lock is not
    //! followed: a `[commands] lock` that asks logind would go round for ever
    static constexpr std::chrono::seconds lock_request_pause{3};
    std::unique_ptr<PowerControl> logind; //!< null: none
    std::unique_ptr<StatusArea> status_area;
    //! How often the idle time is reset while a program asks for it: well
    //! under the shortest time of the settings
    static constexpr std::chrono::seconds awake_interval{30};
    tiny::Timers::Id awake_timer = 0;
    std::unique_ptr<IdleInhibitor> idle_inhibitor;   //!< null: none
    std::unique_ptr<PortalSettings> portal_settings; //!< null: none
    //! Before the widgets that use it
    std::unique_ptr<NotificationCenter> notification_center; //!< null: none
    NotificationToasts wm_toasts;
    //! The icons of the cards, read at the first one
    std::unique_ptr<xdg::IconTheme> notification_icons;
    std::unique_ptr<NotificationCounter> wm_notifications;   //!< null: no panel
    std::unique_ptr<NotificationDialog> notification_dialog; //!< the last one
    tiny::Timers::Id notification_timer = 0;
    tiny::Timers::Id notification_dialog_timer = 0; //!< made again
    //! What the user chose for the groups of notifications (by name of the
    //! program): open or folded
    std::map<std::string, bool> group_choices;
    //! The names of the program that may raise its windows after a click on
    //! its notification, until `permit_timer`
    std::vector<std::string> activation_permit;
    tiny::Timers::Id permit_timer = 0;
    bool tray_wanted = false; //!< `[panel] system_tray`
};

} // namespace tiny::wm
