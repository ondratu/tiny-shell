#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <utility>

#include "wm/shell_theme.h"
#include "x_util.h"
#include "wm/dock.h"
#include "object.h"
#include "wm/window.h"
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/extensions/Xrender.h>
#include <X11/extensions/shape.h>

namespace tiny::wm {

DockButton::DockButton(): DockButton(shell_theme.icon, shell_theme.icon) {}

DockButton::DockButton(int w, int h): tiny::Widget(w, h)
{
    name = "dock_button";
}

DockButton::~DockButton()
{
    if (event_done) {
        XUngrabButton(display, Button1, AnyModifier, window);
        disconnect(Expose);
        disconnect(EnterNotify);
        disconnect(LeaveNotify);
        disconnect(ButtonRelease);
    }
}

void DockButton::set_events(long mask)
{
    tiny::Widget::set_events(ExposureMask | EnterWindowMask | LeaveWindowMask |
                             mask);

    XGrabButton(display, Button1, AnyModifier, window, false, ButtonReleaseMask,
                GrabModeAsync, GrabModeAsync, None, None);

    connect(EnterNotify,
            [this](const XEvent& e) { on_enter_notify(e, nullptr); });
    connect(LeaveNotify,
            [this](const XEvent& e) { on_leave_notify(e, nullptr); });
    connect(ButtonRelease,
            [this](const XEvent& e) { on_button_release(e, nullptr); });
    connect(Expose, [this](const XEvent& e) { on_expose(e, nullptr); });
}

void DockButton::on_enter_notify(const XEvent& e, void*)
{
    is_hover = true;
    on_expose(e, nullptr);
}

void DockButton::on_leave_notify(const XEvent& e, void*)
{
    is_hover = false;
    on_expose(e, nullptr);
}

void DockButton::on_button_release(const XEvent& e, void*)
{
    // TODO: check if release is on window, if not do not call the handler
    if (on_click) {
        on_click(this, e);
    }
}

void DockButton::on_expose(const XEvent&, void*)
{
    const uint8_t state = get_theme_state();

    XSetWindowBackground(display, window, get_style().get_bg(state));
    XClearWindow(display, window);

    if (symbols != nullptr &&
        symbols->draw(window, "view-app-grid", width * 2 / 3,
                      get_style().get_fg(state), width, height)) {
        return;
    }
    GC gc = XCreateGC(display, window, 0, nullptr);
    XSetForeground(display, gc, get_style().get_fg(state));
    XSetLineAttributes(display, gc, 1, LineSolid, CapButt, JoinBevel);

    const int offset = width / 14;
    const unsigned int dot = static_cast<unsigned int>(
            std::max(1L, lround(5 * tiny::theme.scale_factor)));

    for (int y = 3; y <= 11; y += 4) {
        for (int x = 3; x <= 11; x += 4) {
            XFillArc(display, window, gc, x * offset, y * offset, dot, dot, 0,
                     360 * 64);
        }
    }
    XFreeGC(display, gc);
}

DockLine::DockLine(const tiny::Style& style_arg, int w, int h):
    tiny::Widget(w, h), style(style_arg)
{
    name = "dock_line";
}

DockIcon::DockIcon(std::vector<Window*> windows_arg, std::string app_id_arg,
                   const Window::AppIcon& icon):
    DockButton(shell_theme.icon, shell_theme.icon + shell_theme.dock_border),
    windows(std::move(windows_arg)),
    app_id(std::move(app_id_arg)),
    favorite_icon(icon)
{
    if (app_id.empty() && !windows.empty()) {
        app_id = windows[0]->get_app_id();
    }
}

DockIcon::DockIcon(Window* task, std::string app_id_arg,
                   const Window::AppIcon& icon):
    DockIcon(task ? std::vector<Window*>{task} : std::vector<Window*>{},
             std::move(app_id_arg), icon)
{}

DockIcon::~DockIcon()
{
    if (event_done) {
        disconnect(ButtonPress);
        disconnect(MotionNotify);
        disconnect(KeyPress);
    }
    if (target != None) {
        XRenderFreePicture(display, target);
    }
}

bool DockIcon::contains(const Window* window_arg) const
{
    return std::find(windows.begin(), windows.end(), window_arg) !=
           windows.end();
}

void DockIcon::set_events(long mask)
{
    DockButton::set_events(mask | KeyPressMask); // Escape cancels a drag

    // the same grab as the button has, with the press and the moves for a drag
    XGrabButton(display, Button1, AnyModifier, window, false,
                ButtonPressMask | ButtonReleaseMask | ButtonMotionMask,
                GrabModeAsync, GrabModeAsync, None, None);
    for (const unsigned int other : {2u, 3u}) { // Button2, Button3
        XGrabButton(display, other, AnyModifier, window, false,
                    ButtonReleaseMask, GrabModeAsync, GrabModeAsync, None,
                    None);
    }

    connect(ButtonPress, [this](const XEvent& e) { on_button_press(e); });
    connect(MotionNotify, [this](const XEvent& e) { on_motion(e); });
    // the keyboard is grabbed for the time of a drag, so the keys come here
    connect(KeyPress, [this](const XEvent& e) { on_key_press(e); });
}

void DockIcon::on_key_press(const XEvent& e)
{
    if (!dragging || XLookupKeysym(const_cast<XKeyEvent*>(&e.xkey), 0) !=
                             static_cast<KeySym>(XK_Escape)) {
        return;
    }
    dragging = false;
    pressed = false;
    cancelled = true;
    XUngrabKeyboard(display, CurrentTime);
    on_expose(e, nullptr); // full size again, it stays where it is
    if (on_cancel) {
        on_cancel(*this);
    }
    if (track) {
        track(-1);
    }
}

void DockIcon::on_button_press(const XEvent& e)
{
    pressed = draggable && e.xbutton.button == Button1;
    dragging = false;
    cancelled = false;
    press_x = e.xbutton.x_root;
}

void DockIcon::on_motion(const XEvent& e)
{
    if (!pressed) {
        return;
    }
    const int x = e.xmotion.x_root;
    if (!dragging) {
        if (std::abs(x - press_x) < shell_theme.dock_drag) {
            return;
        }
        dragging = true;
        // Escape cancels the drag; the keys come here while the button is down
        XGrabKeyboard(display, window, False, GrabModeAsync, GrabModeAsync,
                      CurrentTime);
        if (track) {
            track(1); // the icon must live until the drop
        }
        on_expose(e, nullptr); // smaller, it will be elsewhere
    }
    if (on_drag) {
        on_drag(*this, x);
    }
}

void DockIcon::on_button_release(const XEvent& e, void* data)
{
    const auto done = track; // the icon may be deleted by the click
    if (done) {
        done(1);
    }
    handle_release(e, data);
    if (done) {
        done(-1);
    }
}

Window* DockIcon::next_window() const
{
    for (size_t i = 0; i < windows.size(); ++i) {
        if (windows[i]->is_focused()) {
            return windows[(i + 1) % windows.size()];
        }
    }
    return windows.empty() ? nullptr : windows[0];
}

void DockIcon::handle_release(const XEvent& e, void* data)
{
    if (e.xbutton.button == Button3) {
        on_menu(this, e);
        return;
    }
    if (e.xbutton.button == Button2) {
        // the release comes to the grab, also from outside of the icon
        if (e.xbutton.x >= 0 && e.xbutton.x < width && e.xbutton.y >= 0 &&
            e.xbutton.y < height) {
            on_middle(this, e);
        }
        return;
    }
    const bool was_dragging = dragging;
    pressed = false;
    dragging = false;
    if (cancelled) { // Escape ended it: the release is not a click either
        cancelled = false;
        return;
    }
    if (was_dragging) { // not a click
        XUngrabKeyboard(display, CurrentTime);
        on_expose(e, nullptr);
        if (on_drop) {
            on_drop(*this, e.xbutton.x_root);
        }
        if (track) {
            track(-1);
        }
        return;
    }
    if (Window* next = next_window()) {
        if (click == DockClick::Minimize && windows.size() == 1 &&
            next->is_focused() && !next->get_minimized() &&
            next->is_minimizable()) {
            next->minimize(); // the window that the user looks at goes away
        } else {
            next->set_focus();
        }
    }
    DockButton::on_button_release(e, data);
}

// The icon of the application is ARGB, so it is composited over the button;
// a small one is scaled to the half
void DockIcon::draw_app_icon(const Window::AppIcon& app_icon, bool small)
{
    if (target == None) { // the window has the default visual, made only once
        const XRenderPictFormat* format = XRenderFindVisualFormat(
                display, XDefaultVisual(display, XDefaultScreen(display)));
        if (format == nullptr) {
            return;
        }
        target = XRenderCreatePicture(display, window, format, 0, nullptr);
    }
    const int w = small ? app_icon.width / 2 : app_icon.width;
    const int h = small ? app_icon.height / 2 : app_icon.height;
    if (small) { // the transform maps the target to the source
        XTransform scale = {{{XDoubleToFixed(2), 0, 0},
                             {0, XDoubleToFixed(2), 0},
                             {0, 0, XDoubleToFixed(1)}}};
        XRenderSetPictureTransform(display, app_icon.picture, &scale);
    }
    XRenderComposite(display, PictOpOver, app_icon.picture, None, target, 0, 0,
                     0, 0, (width - w) / 2, (shell_theme.icon - h) / 2,
                     tiny::x_uint(w), tiny::x_uint(h));
    if (small) {
        XTransform identity = {{{XDoubleToFixed(1), 0, 0},
                                {0, XDoubleToFixed(1), 0},
                                {0, 0, XDoubleToFixed(1)}}};
        XRenderSetPictureTransform(display, app_icon.picture, &identity);
    }
}

DockIcon::Dots DockIcon::dots() const
{
    Dots d;
    d.size = shell_theme.dock_dot;
    d.step = 2 * d.size; // a dot and the same gap
    const size_t room =
            static_cast<size_t>(std::max(1, (width + d.size) / d.step));
    // an icon of a plugin that is marked has one dot, as an application has
    const size_t shown = (windows.empty() && marked ? 1 : windows.size()) +
                         (starting ? 1 : 0);
    d.count = static_cast<int>(std::min(shown, room));
    d.left = (width - (d.count * d.step - d.size)) / 2;
    // in the border of the dock under the icon, close to the edge
    d.top = shell_theme.icon +
            std::max(0, shell_theme.dock_border - d.size - 1);
    return d;
}

void DockIcon::draw_dots(GC gc)
{
    const Dots d = dots();
    for (int i = 0; i < d.count; ++i) {
        const auto number = static_cast<size_t>(i);
        const bool start_dot = starting && i == d.count - 1; // the last one
        const auto state = !start_dot && number < windows.size() &&
                                           windows[number]->is_focused()
                                   ? tiny::Style::State::Hover
                                   : tiny::Style::State::Normal;
        XSetForeground(
                display, gc,
                start_dot && blink
                        ? shell_theme.dock.attention
                        : shell_theme.dock.get_fg(static_cast<uint8_t>(state)));
        XFillArc(display, window, gc, d.left + i * d.step, d.top,
                 tiny::x_uint(d.size), tiny::x_uint(d.size), 0, 360 * 64);
    }
}

void DockIcon::on_expose(const XEvent&, void*)
{
    is_selected = std::any_of(windows.begin(), windows.end(),
                              [](const Window* w) { return w->is_focused(); });

    const int size = shell_theme.icon; // the dots are under it
    GC gc = XCreateGC(display, window, 0, nullptr);
    XSetWindowBackground(display, window,
                         get_style().get_bg(get_theme_state()));
    XClearWindow(display, window);

    const Window* task = get_task();
    const Pixmap icon = task ? task->get_icon() : None;
    const Pixmap icon_mask = task ? task->get_icon_mask() : None;
    const Window::AppIcon& shown = task && task->get_app_icon().picture != None
                                           ? task->get_app_icon()
                                           : favorite_icon;
    if (shown.picture != None) {
        draw_app_icon(shown, dragging);
    } else if (icon && !dragging) {
        if (icon_mask) {
            XGCValues gc_vals;
            gc_vals.clip_mask = icon_mask;
            XChangeGC(display, gc, GCClipMask, &gc_vals);
        }

        XCopyArea(display, icon, window, gc, 0, 0, tiny::x_uint(width),
                  tiny::x_uint(size), 0, 0);
        // the mask clips what is drawn after the icon (the dots) too
        XSetClipMask(display, gc, None);
    } else if (symbols != nullptr &&
               symbols->draw(
                       window,
                       symbol.empty() ? "application-x-executable" : symbol,
                       (dragging ? size / 2 : size) * 2 / 3,
                       symbol.empty()
                               ? lighter(get_style().get_fg(get_theme_state()))
                               : get_style().get_fg(get_theme_state()),
                       width, size)) {
        // the icon of a plugin, or the generic icon of an application that
        // has none (a little weaker)
    } else {
        // TODO: move to wm_window
        XSetForeground(display, gc, get_style().get_fg(get_theme_state()));
        XSetLineAttributes(display, gc, 2, LineSolid, CapButt, JoinBevel);

        const int d = dragging ? size / 2 : size;
        const int shift = (size - d) / 2;
        XDrawArc(display, window, gc, shift + 1, shift + 1, tiny::x_uint(d - 3),
                 tiny::x_uint(d - 3), 0, 360 * 64);
    }
    if (std::any_of(windows.begin(), windows.end(),
                    [](const Window* w) { return w->demands_attention(); })) {
        const int bar = shell_theme.dock_attention_bar;
        XSetForeground(display, gc, shell_theme.dock.attention);
        XFillRectangle(display, window, gc, 0, size - bar, tiny::x_uint(width),
                       tiny::x_uint(bar));
    }
    draw_dots(gc);
    XFreeGC(display, gc);
}

bool DockIcon::add_shape(Pixmap bitmap, int x, int y) const
{
    const Window* task = get_task();
    const Window::AppIcon& shown = task && task->get_app_icon().picture != None
                                           ? task->get_app_icon()
                                           : favorite_icon;
    // the dots under the icon (they are in the bar of the other bars)
    {
        const Dots d = dots();
        GC gc = XCreateGC(display, bitmap, 0, nullptr);
        XSetForeground(display, gc, 1);
        XSetFunction(display, gc, GXor);
        for (int i = 0; i < d.count; ++i) {
            XFillArc(display, bitmap, gc, x + d.left + i * d.step, y + d.top,
                     tiny::x_uint(d.size), tiny::x_uint(d.size), 0, 360 * 64);
        }
        XFreeGC(display, gc);
    }
    if (shown.picture != None) {
        // the alpha channel of the icon is the shape, where it is half or more
        const XRenderPictFormat* format =
                XRenderFindStandardFormat(display, PictStandardA1);
        if (format == nullptr) {
            return false;
        }
        const Picture destination =
                XRenderCreatePicture(display, bitmap, format, 0, nullptr);
        XRenderComposite(display, PictOpOver, shown.picture, None, destination,
                         0, 0, 0, 0, x + (width - shown.width) / 2,
                         y + (shell_theme.icon - shown.height) / 2,
                         tiny::x_uint(shown.width), tiny::x_uint(shown.height));
        XRenderFreePicture(display, destination);
        return true;
    }
    const Pixmap mask = task ? task->get_icon_mask() : None;
    if (task && task->get_icon() != None && mask != None) {
        GC gc = XCreateGC(display, bitmap, 0, nullptr);
        XSetFunction(display, gc, GXor);
        XCopyArea(display, mask, bitmap, gc, 0, 0, tiny::x_uint(width),
                  tiny::x_uint(shell_theme.icon), x, y);
        XFreeGC(display, gc);
        return true;
    }
    return false;
}

std::vector<DockGroup> group_dock(const std::vector<std::string>& favorites,
                                  const std::vector<std::string>& task_keys)
{
    std::vector<DockGroup> groups;
    std::vector<char> placed(task_keys.size(), 0);
    for (size_t i = 0; i < favorites.size(); ++i) {
        DockGroup group;
        group.favorite = static_cast<int>(i);
        group.key = favorites[i];
        for (size_t j = 0; j < task_keys.size(); ++j) {
            if (!placed[j] && task_keys[j] == favorites[i]) {
                placed[j] = 1;
                group.tasks.push_back(j);
            }
        }
        groups.push_back(std::move(group));
    }
    const size_t first_other = groups.size();
    for (size_t j = 0; j < task_keys.size(); ++j) {
        if (placed[j]) {
            continue;
        }
        const auto same = [&](const DockGroup& group) {
            return !task_keys[j].empty() && group.key == task_keys[j];
        };
        const auto found = std::find_if(
                groups.begin() + static_cast<std::ptrdiff_t>(first_other),
                groups.end(), same);
        if (found != groups.end()) {
            found->tasks.push_back(j);
        } else {
            groups.push_back({-1, task_keys[j], {j}});
        }
    }
    return groups;
}

size_t drop_position(const std::vector<int>& centers, int x)
{
    return static_cast<size_t>(std::count_if(centers.begin(), centers.end(),
                                             [x](int c) { return c < x; }));
}

std::string menu_title(std::string_view title, size_t max_chars)
{
    if (title.empty()) {
        return "Untitled";
    }
    size_t chars = 0;
    for (size_t i = 0; i < title.size(); ++i) {
        // a byte 10xxxxxx continues a character
        if ((static_cast<unsigned char>(title[i]) & 0xC0) == 0x80) {
            continue;
        }
        if (chars++ == max_chars) {
            return std::string(title.substr(0, i)) + "\xE2\x80\xA6";
        }
    }
    return std::string(title);
}

MenuPlace place_menu(int x, int y, int width, int height, bool above,
                     bool centered, int screen_width, int screen_height)
{
    const int left = centered ? x - width / 2 : x;
    const int top = above ? y - height : y;
    return {std::max(0, std::min(left, screen_width - width)),
            std::max(0, std::min(top, screen_height - height))};
}

DockMenu::DockMenu(): tiny::Popover(1, shell_theme.popup_item_height)
{
    name = "wm_dockmenu";
}

DockMenu::~DockMenu() = default;

void DockMenu::unmap()
{
    const bool was_maped = is_maped;
    tiny::Popover::unmap();
    if (was_maped && on_hide) {
        on_hide();
    }
}

void DockMenu::set_items(const std::vector<std::string>& labels)
{
    if (!is_realized) {
        return;
    }
    for (const auto& button : items) {
        remove(button.get());
    }
    items.clear();

    const int item_height = shell_theme.popup_item_height;
    const int padding = shell_theme.menu_padding;
    int text = 0;
    for (const std::string& label : labels) {
        items.push_back(
                std::make_unique<tiny::LabelButton>(1, item_height, label));
        text = std::max(text, items.back()->text_width());
    }
    content_w = text + 2 * padding;
    content_h = static_cast<int>(labels.size()) * item_height;

    for (size_t i = 0; i < items.size(); ++i) {
        tiny::LabelButton* button = items[i].get();
        button->resize(content_w, item_height); // not realized yet
        button->set_text_padding(padding);
        button->set_border(0);
        add(button, 0, static_cast<int>(i) * item_height);
        button->on_click.connect([this, i](const XEvent&) {
            if (on_item) {
                on_item(i);
            }
        });
        if (is_maped) {
            button->map_all();
        }
    }
    resize(content_w, content_h);
    width = content_w; // the server tells later, popup() needs it now
    height = content_h;
}

Dock::Dock():
    tiny::Box(tiny::Box::Type::Horizontal,
              shell_theme.icon + shell_theme.dock_border * 2,
              shell_theme.icon + shell_theme.dock_border * 2),
    mark(shell_theme.dock_mark, shell_theme.dock_marker, shell_theme.icon)
{
    name = "wm_dock";
    set_style_override(&shell_theme.dock_widgets);
    menu.set_style_override(&shell_theme.dock_widgets);
    windows_menu.set_style_override(&shell_theme.dock_widgets);
    menu.on_item = [this](size_t index) { choose(index); };
    menu.on_hide = [this] {
        windows_menu.unmap();
        if (on_menu_closed) {
            on_menu_closed();
        }
    };
    menu.add_nested(&windows_menu);
    // a click outside of the submenu closes both
    windows_menu.on_hide = [this] { menu.unmap(); };
    windows_menu.on_item = [this](size_t index) {
        Window* chosen =
                index < menu_windows.size() ? menu_windows[index] : nullptr;
        hide_menus();
        if (chosen && contains(chosen)) {
            chosen->set_focus();
        }
    };
}

Dock::~Dock()
{
    for (const DockIcon* task_icon : icons) {
        delete task_icon;
    }
    icons.clear();
}

void Dock::add(Window* window_arg)
{
    if (contains(window_arg)) {
        return;
    }
    tasks.push_back(window_arg);
    starting.erase(window_arg->get_app_id()); // it has started
    rebuild();
}

void Dock::remove(Window* window_arg)
{
    const auto it = std::find(tasks.begin(), tasks.end(), window_arg);
    if (it == tasks.end()) {
        return;
    }
    tasks.erase(it);
    // the window is not in the dock any more, or is gone (then nothing happens)
    XDeleteProperty(display, window_arg->get_child(),
                    tiny::get_display()._NET_WM_ICON_GEOMETRY);
    if (std::find(menu_windows.begin(), menu_windows.end(), window_arg) !=
        menu_windows.end()) {
        hide_menus(); // the list of the windows is not true any more
    }
    rebuild();
}

void Dock::set_favorites(std::vector<DockFavorite> list)
{
    favorites = std::move(list);
    rebuild();
}

bool Dock::contains(const Window* window_arg) const
{
    return std::find(tasks.begin(), tasks.end(), window_arg) != tasks.end();
}

bool Dock::is_favorite(const std::string& id) const
{
    return std::any_of(
            favorites.begin(), favorites.end(),
            [&id](const DockFavorite& favorite) { return favorite.id == id; });
}

std::vector<Window*> Dock::windows_of(const std::string& app_id) const
{
    std::vector<Window*> found;
    std::copy_if(tasks.begin(), tasks.end(), std::back_inserter(found),
                 [&app_id](const Window* task) {
                     return task->get_app_id() == app_id;
                 });
    return found;
}

void Dock::clear()
{
    if (separator) {
        Box::remove(separator.get());
        separator.reset();
    }
    if (extra_separator) {
        Box::remove(extra_separator.get());
        extra_separator.reset();
    }
    // the icons after the removed one move, so go from the last one
    for (auto it = icons.rbegin(); it != icons.rend(); ++it) {
        Box::remove(*it);
        delete *it;
    }
    icons.clear();
    icon_x.clear();
}

void Dock::track_handler(int change)
{
    handling += change;
    if (handling == 0 && rebuild_later) {
        rebuild_later = false;
        rebuild();
    }
}

std::string task_key(const Window* task)
{
    if (!task->get_app_id().empty()) {
        return task->get_app_id();
    }
    if (!task->get_wm_class().empty()) {
        return "class:" + task->get_wm_class();
    }
    return {};
}

void Dock::rebuild()
{
    if (handling > 0) { // the icon of the click is still working
        rebuild_later = true;
        return;
    }
    if (!is_realized) { // the icons are made when the dock is realized
        return;
    }
    clear();

    std::vector<std::string> favorite_ids;
    favorite_ids.reserve(favorites.size());
    for (const DockFavorite& favorite : favorites) {
        favorite_ids.push_back(favorite.id);
    }
    std::vector<std::string> keys;
    keys.reserve(tasks.size());
    for (const Window* task : tasks) {
        keys.push_back(task_key(task));
    }

    const auto groups = group_dock(favorite_ids, keys);
    const int border = shell_theme.dock_border;
    const bool with_favorites = !favorites.empty();
    for (const DockGroup& group : groups) {
        if (with_favorites && group.favorite < 0 && !separator) {
            separator = make_separator();
        }
        std::vector<Window*> windows;
        windows.reserve(group.tasks.size());
        for (const size_t number : group.tasks) {
            windows.push_back(tasks[number]);
        }
        const DockFavorite* favorite =
                group.favorite < 0
                        ? nullptr
                        : &favorites[static_cast<size_t>(group.favorite)];
        auto* task_icon =
                favorite ? new DockIcon(windows, favorite->id, favorite->icon)
                         : new DockIcon(windows);
        task_icon->set_icons(symbols);
        task_icon->set_draggable(favorite != nullptr);
        task_icon->set_click(click);
        task_icon->set_starting(starting.count(task_icon->get_app_id()) > 0);
        task_icon->set_blink(blink);
        task_icon->on_click.connect([this, task_icon](const XEvent&) {
            if (!task_icon->get_task() && on_launch) {
                on_launch(task_icon->get_app_id());
            }
        });
        task_icon->on_menu.connect([this, task_icon](const XEvent& e) {
            show_menu(*task_icon, e.xbutton);
        });
        task_icon->on_middle.connect([this, task_icon](const XEvent&) {
            // another instance, as "New Window" of the menu does
            if (!task_icon->get_app_id().empty() && on_launch) {
                on_launch(task_icon->get_app_id());
            }
        });
        task_icon->on_drag = [this](const DockIcon& dragged, int x_root) {
            drag(dragged, x_root);
        };
        task_icon->on_drop = [this](const DockIcon& dragged, int x_root) {
            drop(dragged, x_root);
        };
        task_icon->on_cancel = [this](const DockIcon&) {
            mark.unmap();
            update_shape();
        };
        task_icon->track = [this](int change) { track_handler(change); };
        icons.push_back(task_icon);
        icon_x.push_back(get_start_offset() + border);
        push_start(task_icon, border, border);
        task_icon->map_all();
    }
    // the icons of the plugins, after the applications
    const bool with_applications = !icons.empty();
    for (const ExtraSlot& slot : extras) {
        if (with_applications && !extra_separator) {
            extra_separator = make_separator();
        }
        auto* extra_icon = new DockIcon(std::vector<Window*>{});
        extra_icon->set_icons(symbols);
        extra_icon->set_symbol(slot.look.icon);
        extra_icon->set_marked(slot.look.marked);
        extra_icon->set_extra(slot.id);
        const int id = slot.id;
        extra_icon->on_click.connect([this, id](const XEvent&) {
            const auto found = std::find_if(
                    extras.begin(), extras.end(),
                    [id](const ExtraSlot& other) { return other.id == id; });
            if (found != extras.end() && found->on_click) {
                const auto call = found->on_click; // it may change the dock
                call();
            }
        });
        extra_icon->on_menu.connect([this, extra_icon](const XEvent& e) {
            show_extra_menu(*extra_icon, e.xbutton);
        });
        extra_icon->track = [this](int change) { track_handler(change); };
        icons.push_back(extra_icon);
        icon_x.push_back(get_start_offset() + border);
        push_start(extra_icon, border, border);
        extra_icon->map_all();
    }
    resize_to_children();
}

std::unique_ptr<DockLine> Dock::make_separator()
{
    // not from edge to edge of the icons
    const int inset = shell_theme.icon / 6;
    auto line = std::make_unique<DockLine>(shell_theme.dock_separator,
                                           shell_theme.dock_line,
                                           shell_theme.icon - 2 * inset);
    push_start(line.get(), shell_theme.dock_border,
               shell_theme.dock_border + inset);
    line->map();
    return line;
}

int Dock::add_extra(DockExtra look, std::function<void()> on_click,
                    std::function<void(size_t)> on_item)
{
    const int id = next_extra++;
    extras.push_back(
            {id, std::move(look), std::move(on_click), std::move(on_item)});
    rebuild();
    return id;
}

void Dock::set_extra(int id, const DockExtra& look)
{
    const auto found =
            std::find_if(extras.begin(), extras.end(),
                         [id](const ExtraSlot& slot) { return slot.id == id; });
    if (found == extras.end() || found->look == look) {
        return;
    }
    if (menu_extra == id) { // its items are not true any more
        hide_menus();
    }
    found->look = look;
    rebuild();
}

void Dock::remove_extra(int id)
{
    const auto found =
            std::find_if(extras.begin(), extras.end(),
                         [id](const ExtraSlot& slot) { return slot.id == id; });
    if (found == extras.end()) {
        return;
    }
    if (menu_extra == id) {
        hide_menus();
    }
    extras.erase(found);
    rebuild();
}

const DockIcon* Dock::extra_icon(int id) const
{
    const auto found = std::find_if(icons.begin(), icons.end(),
                                    [id](const DockIcon* candidate) {
                                        return candidate->get_extra() == id;
                                    });
    return found == icons.end() ? nullptr : *found;
}

void Dock::publish_icon_geometry(const tiny::Rect& place)
{
    for (size_t i = 0; i < icons.size(); ++i) {
        // the square of the icon, the dots of the windows are under it
        const long geometry[] = {place.x + icon_x[i],
                                 place.y + shell_theme.dock_border,
                                 shell_theme.icon, shell_theme.icon};
        for (const Window* task : icons[i]->get_windows()) {
            XChangeProperty(display, task->get_child(),
                            tiny::get_display()._NET_WM_ICON_GEOMETRY,
                            XA_CARDINAL, 32, PropModeReplace,
                            reinterpret_cast<const unsigned char*>(geometry),
                            4);
        }
    }
}

size_t Dock::drop_place(const DockIcon& dragged, int x_root) const
{
    ::Window child;
    int x = 0;
    int y = 0;
    XTranslateCoordinates(display, window, parent, 0, 0, &x, &y, &child);

    std::vector<int> centers;
    for (size_t i = 0; i < icons.size(); ++i) {
        if (icons[i]->is_draggable() && icons[i] != &dragged) {
            centers.push_back(x + icon_x[i] + icons[i]->get_width() / 2);
        }
    }
    return drop_position(centers, x_root);
}

void Dock::drag(const DockIcon& dragged, int x_root)
{
    // the left edge of the mark: between the other favorites
    std::vector<int> edges; // left and right edge of every other favorite
    for (size_t i = 0; i < icons.size(); ++i) {
        if (icons[i]->is_draggable() && icons[i] != &dragged) {
            edges.push_back(icon_x[i]);
            edges.push_back(icon_x[i] + icons[i]->get_width());
        }
    }
    if (edges.empty()) { // nowhere else to go
        return;
    }
    const size_t place = drop_place(dragged, x_root);
    // the place is one of the gaps between the other favorites, and each of
    // them has two edges
    assert(place * 2 <= edges.size());
    const int border = shell_theme.dock_border;
    int x;
    if (place == 0) {
        x = edges.front() - border / 2;
    } else if (place * 2 == edges.size()) {
        x = edges.back() + border / 2;
    } else {
        x = (edges[place * 2 - 1] + edges[place * 2]) / 2;
    }
    XMoveWindow(display, mark.get_window(), x - shell_theme.dock_marker / 2,
                border);
    mark.map();
    XRaiseWindow(display, mark.get_window());
    update_shape(); // the mark sticks out above the half bar too
}

void Dock::drop(const DockIcon& dragged, int x_root)
{
    mark.unmap();
    update_shape();
    if (!on_move_favorite || !dragged.is_draggable()) {
        return;
    }
    size_t current = 0; // the place it has among the favorites
    for (const DockIcon* other : icons) {
        if (other == &dragged) {
            break;
        }
        current += other->is_draggable();
    }
    const size_t place = drop_place(dragged, x_root);
    if (place != current) {
        on_move_favorite(dragged.get_app_id(), place);
    }
}

void Dock::show_menu(const DockIcon& task_icon, const XButtonEvent& be)
{
    // above the icon, the dock is at the bottom of the screen
    open_menu(task_icon.get_app_id(), task_icon.get_windows(), be.x_root,
              be.y_root - be.y, true);
}

void Dock::show_extra_menu(const DockIcon& extra_icon, const XButtonEvent& be)
{
    const int id = extra_icon.get_extra();
    const auto found =
            std::find_if(extras.begin(), extras.end(),
                         [id](const ExtraSlot& slot) { return slot.id == id; });
    if (found == extras.end() || found->look.items.empty()) {
        return;
    }
    hide_menus();
    menu_app.clear();
    menu_windows.clear();
    menu_extra = id;
    entries.clear();
    std::vector<std::string> labels;
    for (size_t i = 0; i < found->look.items.size(); ++i) {
        entries.push_back({Item::Extra, i});
        labels.push_back(menu_title(found->look.items[i], 48));
    }
    place_menu_at(labels, be.x_root, be.y_root - be.y, true);
}

void Dock::popup_menu(const std::string& app_id, int x_root, int y_root)
{
    open_menu(app_id, windows_of(app_id), x_root, y_root, false);
}

void Dock::open_menu(const std::string& app_id, std::vector<Window*> windows,
                     int x, int y, bool above)
{
    if (app_id.empty() && windows.empty()) { // nothing to do with it
        return;
    }
    hide_menus();
    menu_app = app_id;
    menu_windows = std::move(windows);
    menu_extra = 0;
    entries.clear();
    std::vector<std::string> labels;
    const auto item = [&](Item kind, std::string label, size_t number = 0) {
        entries.push_back({kind, number});
        labels.push_back(std::move(label));
    };

    const bool runs = !menu_windows.empty();
    if (!app_id.empty()) {
        item(Item::NewWindow, "New Window");
        if (list_actions) {
            size_t number = 0;
            for (std::string& action_name : list_actions(app_id)) {
                item(Item::Action, std::move(action_name), number++);
            }
        }
    }
    if (runs) {
        item(Item::Windows, "All Windows \xE2\x80\xBA");
    }
    if (std::any_of(menu_windows.begin(), menu_windows.end(),
                    [](const Window* w) {
                        return !w->get_minimized() && w->is_minimizable();
                    })) {
        item(Item::Minimize, menu_windows.size() == 1 ? "Minimize Window"
                                                      : "Minimize All Windows");
    }
    if (!app_id.empty()) {
        item(Item::Favorite, is_favorite(app_id) ? "Remove from Favorites"
                                                 : "Add to Favorites");
    }
    if (runs) {
        item(Item::Close,
             menu_windows.size() == 1 ? "Close Window" : "Close All Windows");
    }
    place_menu_at(labels, x, y, above);
}

void Dock::place_menu_at(const std::vector<std::string>& labels, int x, int y,
                         bool above)
{
    menu.set_items(labels);

    XWindowAttributes screen;
    XGetWindowAttributes(display, parent, &screen);
    const int border = 2 * menu.get_border();
    menu_place = place_menu(x, y, menu.content_width() + border,
                            menu.content_height() + border, above, above,
                            screen.width, screen.height);
    // popup() puts the middle of the menu at x
    menu.popup(menu_place.x + menu.content_width() / 2, menu_place.y);
}

void Dock::choose(size_t index)
{
    if (index >= entries.size()) {
        hide_menus();
        return;
    }
    const Entry entry = entries[index];
    if (entry.kind == Item::Windows) {
        open_windows_menu(index);
        return;
    }
    const std::string app = menu_app;
    const std::vector<Window*> windows = menu_windows;
    const int extra = menu_extra;
    hide_menus();
    switch (entry.kind) {
        case Item::Extra: {
            const auto found = std::find_if(
                    extras.begin(), extras.end(),
                    [extra](const ExtraSlot& s) { return s.id == extra; });
            if (found != extras.end() && found->on_item) {
                const auto call = found->on_item; // it may change the dock
                call(entry.number);
            }
            break;
        }
        case Item::NewWindow:
            if (on_launch) {
                on_launch(app);
            }
            break;
        case Item::Action:
            if (on_action) {
                on_action(app, entry.number);
            }
            break;
        case Item::Favorite:
            if (on_toggle_favorite) {
                on_toggle_favorite(app);
            }
            break;
        case Item::Minimize:
            for (Window* hidden : windows) {
                if (contains(hidden) && hidden->is_minimizable()) {
                    hidden->minimize();
                }
            }
            break;
        case Item::Close:
            for (Window* closed : windows) {
                if (contains(closed)) {
                    closed->close();
                }
            }
            break;
        case Item::Windows:
            break;
    }
}

void Dock::open_windows_menu(size_t index)
{
    std::vector<std::string> titles;
    titles.reserve(menu_windows.size());
    for (const Window* listed : menu_windows) {
        titles.push_back(menu_title(listed->get_wm_name(), 40));
    }
    windows_menu.set_items(titles);

    XWindowAttributes screen;
    XGetWindowAttributes(display, parent, &screen);
    const int border = 2 * windows_menu.get_border();
    const int w = windows_menu.content_width() + border;
    const int h = windows_menu.content_height() + border;
    const int menu_w = menu.content_width() + 2 * menu.get_border();
    // to the right of the item, or to the left when there is no room
    int x = menu_place.x + menu_w;
    if (x + w > screen.width) {
        x = menu_place.x - w;
    }
    const MenuPlace place =
            place_menu(x,
                       menu_place.y + static_cast<int>(index) *
                                              shell_theme.popup_item_height,
                       w, h, false, false, screen.width, screen.height);
    windows_menu.popup(place.x + windows_menu.content_width() / 2, place.y);
    // the catcher of the submenu covers the screen, the menu stays usable
    XRaiseWindow(display, menu.get_window());
    XRaiseWindow(display, windows_menu.get_window());
}

void Dock::hide_menus()
{
    windows_menu.unmap();
    menu.unmap();
}

void Dock::resize_to_children()
{
    resize(get_start_offset() + icon.get_width() + 2 * shell_theme.dock_border,
           height);
}

void Dock::redraw(const Window* window_arg, const XEvent& e)
{
    for (DockIcon* task_icon : icons) {
        if (task_icon->contains(window_arg)) {
            task_icon->redraw(e);
            if (bar != DockBar::Full) {
                update_shape(); // the icon may have another glyph
            }
        }
    }
}

void Dock::realize(::Window parent_arg, int x, int y)
{
    tiny::Box::realize(parent_arg, x, y);

    push_back(&icon, shell_theme.dock_border, shell_theme.dock_border);
    mark.realize(window, 0, shell_theme.dock_border);
    menu.realize(parent_arg);
    windows_menu.realize(parent_arg);
    if (!tasks.empty() || !favorites.empty() || !extras.empty()) {
        rebuild(); // they came before the dock; it is moved by its size
    }
    update_shape(); // when `set_bar` came before the dock
}

void Dock::set_icons(SymbolicIcons* symbolic)
{
    symbols = symbolic;
    icon.set_icons(symbolic);
}

tiny::Rect Dock::place_for(int w, int h) const
{
    tiny::Rect on = on_monitor;
    if (on.width <= 0 || on.height <= 0) {
        XWindowAttributes attrs;
        XGetWindowAttributes(display, parent, &attrs);
        on = {0, 0, attrs.width, attrs.height};
    }
    return {on.x + on.width / 2 - w / 2,
            on.y + on.height - h - shell_theme.dock_border, w, h};
}

tiny::Rect Dock::area() const
{
    return place_for(wanted_width > 0 ? wanted_width : width,
                     wanted_height > 0 ? wanted_height : height);
}

void Dock::set_screen(const tiny::Rect& monitor)
{
    on_monitor = monitor;
    if (is_realized) {
        const tiny::Rect place = area();
        XMoveWindow(display, window, place.x, place.y);
        publish_icon_geometry(place);
    }
}

void Dock::resize(int w, int h)
{
    Box::resize(w, h);
    wanted_width = w;
    wanted_height = h;

    if (is_realized) {
        // the width is the old one until the server tells
        const tiny::Rect place = place_for(w, h);
        XMoveWindow(display, window, place.x, place.y);
        publish_icon_geometry(place);
        update_shape();
    }
}

void Dock::start_feedback(const std::string& app_id, Clock::time_point until)
{
    if (app_id.empty()) {
        return;
    }
    starting[app_id] = until;
    rebuild();
}

bool Dock::step_starting(Clock::time_point now)
{
    bool dropped = false;
    for (auto it = starting.begin(); it != starting.end();) {
        if (it->second <= now) {
            it = starting.erase(it);
            dropped = true;
        } else {
            ++it;
        }
    }
    if (dropped) {
        rebuild(); // one dot less
    }
    blink = !blink;
    for (DockIcon* task_icon : icons) {
        if (task_icon->is_starting()) {
            task_icon->set_blink(blink);
            task_icon->redraw(XEvent{});
        }
    }
    return !starting.empty();
}

void Dock::set_click(DockClick value)
{
    click = value;
    for (DockIcon* task_icon : icons) {
        task_icon->set_click(value);
    }
}

void Dock::set_bar(DockBar value)
{
    bar = value;
    update_shape();
}

void Dock::update_shape()
{
    if (!is_realized) {
        return;
    }
    int event_base;
    int error_base;
    if (bar == DockBar::Full) {
        if (shaped) { // all of the window again
            XShapeCombineMask(display, window, ShapeBounding, 0, 0, None,
                              ShapeSet);
            shaped = false;
        }
        return;
    }
    if (!XShapeQueryExtension(display, &event_base, &error_base)) {
        return;
    }
    const int w = wanted_width > 0 ? wanted_width : width;
    const int h = wanted_height > 0 ? wanted_height : height;
    const Pixmap mask =
            XCreatePixmap(display, window, tiny::x_dim(w), tiny::x_dim(h), 1);
    GC gc = XCreateGC(display, mask, 0, nullptr);
    XSetForeground(display, gc, 0);
    XFillRectangle(display, mask, gc, 0, 0, tiny::x_dim(w), tiny::x_dim(h));
    XSetForeground(display, gc, 1);
    if (bar == DockBar::Half) {
        XFillRectangle(display, mask, gc, 0, h / 2, tiny::x_dim(w),
                       tiny::x_dim(h - h / 2));
    }
    // what sticks out above the bar: the glyphs of the icons (copied with "or",
    // the bar stays), the squares of the others
    XSetFunction(display, gc, GXor);
    const int border = shell_theme.dock_border;
    for (size_t i = 0; i < icons.size(); ++i) {
        if (!icons[i]->add_shape(mask, icon_x[i], border)) {
            XFillRectangle(display, mask, gc, icon_x[i], border,
                           tiny::x_dim(icons[i]->get_width()),
                           tiny::x_dim(icons[i]->get_height()));
        }
    }
    // the button, the line and the mark of a drag are squares; the server has
    // their places (the button keeps its distance to the right edge)
    for (const Widget* other :
         {static_cast<const Widget*>(&icon),
          static_cast<const Widget*>(separator.get()),
          static_cast<const Widget*>(extra_separator.get()),
          static_cast<const Widget*>(&mark)}) {
        XWindowAttributes attrs;
        if (other != nullptr && (other->get_maped() || other == &icon) &&
            other->get_realized() &&
            XGetWindowAttributes(display, other->get_window(), &attrs)) {
            XFillRectangle(display, mask, gc, attrs.x, attrs.y,
                           tiny::x_dim(attrs.width), tiny::x_dim(attrs.height));
        }
    }
    XShapeCombineMask(display, window, ShapeBounding, 0, 0, mask, ShapeSet);
    shaped = true;
    XFreeGC(display, gc);
    XFreePixmap(display, mask);
}

} // namespace tiny::wm
