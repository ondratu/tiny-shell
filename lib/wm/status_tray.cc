#include "wm/status_tray.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include "image/pixmap.h"
#include "wm/panel.h"
#include "wm/shell_theme.h"
#include "wm/status_icon.h"
#include "x_util.h"

namespace tiny::wm {

namespace {

//! The distance of a notch of the wheel, as the toolkits report it
constexpr int wheel_step = 120;

} // namespace

StatusIcon::StatusIcon(std::string key_arg):
    tiny::Widget(shell_theme.tray_icon + 2 * shell_theme.tray_gap,
                 shell_theme.panel),
    key(std::move(key_arg))
{
    name = "wm_status_icon";
}

StatusIcon::~StatusIcon()
{
    if (event_done) {
        disconnect(Expose);
        disconnect(EnterNotify);
        disconnect(LeaveNotify);
        disconnect(ButtonPress);
        disconnect(ButtonRelease);
    }
    free_picture();
}

void StatusIcon::set_events(long mask)
{
    tiny::Widget::set_events(ExposureMask | EnterWindowMask | LeaveWindowMask |
                             ButtonPressMask | ButtonReleaseMask | mask);
    for (const int event_type :
         {Expose, EnterNotify, LeaveNotify, ButtonPress, ButtonRelease}) {
        connect(static_cast<uint16_t>(event_type),
                [this](const XEvent& e) { on_event(e); });
    }
}

void StatusIcon::on_event(const XEvent& e)
{
    switch (e.type) {
        case Expose:
            draw();
            break;
        case EnterNotify:
        case LeaveNotify:
            hover = e.type == EnterNotify;
            draw();
            if (on_hover) {
                on_hover(hover);
            }
            break;
        case ButtonPress: // the wheel
            if (e.xbutton.button > Button3 && on_button) {
                on_button(e.xbutton);
            }
            break;
        case ButtonRelease:
            if (e.xbutton.button <= Button3 && e.xbutton.x >= 0 &&
                e.xbutton.y >= 0 && e.xbutton.x < width &&
                e.xbutton.y < height && on_button) {
                on_button(e.xbutton); // not released somewhere else
            }
            break;
        default:
            break;
    }
}

void StatusIcon::set_hover(bool over)
{
    hover = over;
    draw();
}

void StatusIcon::free_picture()
{
    if (picture != None) {
        XRenderFreePicture(display, picture);
        picture = None;
    }
    if (pixmap != None) {
        XFreePixmap(display, pixmap);
        pixmap = None;
    }
}

void StatusIcon::set_picture(const std::optional<image::Image>& source)
{
    free_picture();
    if (is_realized && source && source->valid()) {
        pixmap = image::create_pixmap(display, parent, *source);
        if (pixmap != None) {
            picture = image::create_argb_picture(display, pixmap);
            picture_width = source->width;
            picture_height = source->height;
        }
    }
    draw();
}

void StatusIcon::restyle()
{
    tiny::Widget::restyle();
    draw();
}

void StatusIcon::draw()
{
    if (!is_realized) {
        return;
    }
    const auto state = static_cast<uint8_t>(hover ? tiny::Style::State::Hover
                                                  : tiny::Style::State::Normal);
    XSetWindowBackground(display, window, get_style().get_bg(state));
    XClearWindow(display, window);
    XWindowAttributes attrs;
    if (picture == None || XGetWindowAttributes(display, window, &attrs) == 0) {
        return;
    }
    const XRenderPictFormat* format =
            XRenderFindVisualFormat(display, attrs.visual);
    if (format == nullptr) {
        return;
    }
    const Picture target =
            XRenderCreatePicture(display, window, format, 0, nullptr);
    XRenderComposite(display, PictOpOver, picture, None, target, 0, 0, 0, 0,
                     (width - picture_width) / 2, (height - picture_height) / 2,
                     x_uint(picture_width), x_uint(picture_height));
    XRenderFreePicture(display, target);
}

StatusTray::StatusTray(Panel& panel_arg, ::Window root_arg,
                       StatusNotifier& notifier_arg, SymbolicIcons& symbols_arg,
                       tiny::Timers& timers_arg, ThemeSource theme_source_arg):
    panel(panel_arg),
    display(tiny::get_display()),
    root(root_arg),
    notifier(notifier_arg),
    symbols(symbols_arg),
    timers(timers_arg),
    theme_source(std::move(theme_source_arg))
{
    menu.realize(root);
    menu.on_choose = [this](const MenuRow& row, Time time) {
        // the rows are made again: not while one of them handles its click,
        // so a copy of it waits for the loop
        timers.cancel(later);
        later = timers.after(std::chrono::milliseconds(0),
                             [this, chosen = MenuRow(row), time] {
                                 later = 0;
                                 choose(chosen, time);
                             });
    };
    menu.on_hide = [this] {
        want_open = false;
        client.reset();
        menu_key.clear();
    };
    notifier.on_changed = [this](const StatusItem& item) { update(item); };
    notifier.on_removed = [this](const std::string& key) { remove(key); };
    for (const StatusItem* item : notifier.items()) {
        if (item->ready) {
            update(*item);
        }
    }
}

StatusTray::~StatusTray()
{
    notifier.on_changed = nullptr;
    notifier.on_removed = nullptr;
    timers.cancel(later);
    menu.on_hide = nullptr;
    client.reset();
    for (const auto& icon : icons) {
        panel.remove(icon.get());
    }
}

StatusIcon* StatusTray::find(const std::string& key) const
{
    const auto it =
            std::find_if(icons.begin(), icons.end(), [&key](const auto& icon) {
                return icon->get_key() == key;
            });
    return it == icons.end() ? nullptr : it->get();
}

void StatusTray::draw_icon(StatusIcon& icon, const StatusItem& item)
{
    if (!theme) {
        theme = theme_source();
    }
    const auto state = static_cast<uint8_t>(tiny::Style::State::Normal);
    icon.set_picture(
            status_icon_image(item, shell_theme.tray_icon, *theme, symbols,
                              shell_theme.panel_widgets.get_fg(state)));
}

void StatusTray::update(const StatusItem& item)
{
    const std::string key = item.key();
    if (!item.visible()) {
        remove(key);
        return;
    }
    StatusIcon* icon = find(key);
    if (icon == nullptr) {
        icons.push_back(std::make_unique<StatusIcon>(key));
        icon = icons.back().get();
        icon->on_button = [this, key](const XButtonEvent& e) {
            on_button(key, e);
        };
        panel.add_applet(icon, PanelGroup::Tray);
    }
    draw_icon(*icon, item);
}

void StatusTray::remove(const std::string& key)
{
    if (key == menu_key) {
        close_menu();
    }
    const auto it =
            std::find_if(icons.begin(), icons.end(), [&key](const auto& icon) {
                return icon->get_key() == key;
            });
    if (it != icons.end()) {
        panel.remove(it->get());
        icons.erase(it);
    }
}

void StatusTray::restyle()
{
    menu.restyle();
    for (const auto& icon : icons) {
        const StatusItem* item = notifier.find(icon->get_key());
        icon->restyle();
        if (item != nullptr) {
            draw_icon(*icon, *item); // symbolic icons have the color of text
        }
    }
}

void StatusTray::close_menu()
{
    want_open = false;
    menu.unmap(); // `on_hide` forgets the rest when it was shown
    client.reset();
    menu_key.clear();
}

void StatusTray::anchor_of(const std::string& key, const XButtonEvent& e,
                           int& x, int& top) const
{
    const StatusIcon* icon = find(key);
    int left = 0;
    int above = 0;
    ::Window child = None;
    if (icon != nullptr &&
        XTranslateCoordinates(display, icon->get_window(), root, 0, 0, &left,
                              &above, &child) != 0) {
        x = left + icon->get_width() / 2;
        top = above + icon->get_height();
    } else {
        x = e.x_root;
        top = e.y_root;
    }
}

void StatusTray::on_button(const std::string& key, const XButtonEvent& e)
{
    const StatusItem* item = notifier.find(key);
    if (item == nullptr) {
        return;
    }
    switch (e.button) {
        case Button1: {
            if (item->item_is_menu && !item->menu.empty()) {
                open_menu(key, e);
                break;
            }
            const std::weak_ptr<bool> here = alive;
            notifier.activate(key, e.x_root, e.y_root, [this, here, key, e] {
                if (here.expired()) {
                    return;
                }
                const StatusItem* still = notifier.find(key);
                if (still != nullptr && !still->menu.empty()) {
                    open_menu(key, e);
                } else {
                    notifier.context_menu(key, e.x_root, e.y_root);
                }
            });
            break;
        }
        case Button2:
            notifier.secondary_activate(key, e.x_root, e.y_root);
            break;
        case Button3:
            if (item->menu.empty()) {
                notifier.context_menu(key, e.x_root, e.y_root);
            } else {
                open_menu(key, e);
            }
            break;
        case Button4:
        case Button5:
            notifier.scroll(key, e.button == Button4 ? wheel_step : -wheel_step,
                            false);
            break;
        default: // 6 and 7: the wheel to the side
            notifier.scroll(key, e.button == 6 ? wheel_step : -wheel_step,
                            true);
            break;
    }
}

void StatusTray::open_menu(const std::string& key, const XButtonEvent& e)
{
    const StatusItem* item = notifier.find(key);
    if (item == nullptr || item->menu.empty()) {
        return;
    }
    close_menu();
    menu_key = key;
    open_submenus.clear();
    anchor_of(key, e, menu_x, menu_top);
    want_open = true;
    client = std::make_unique<DbusMenu>(notifier.get_bus(), item->service,
                                        item->menu);
    client->on_changed = [this] { show_menu(); };
    const int x = e.x_root;
    const int y = e.y_root;
    // the program may show a menu of its own
    client->on_failed = [this, key, x, y] {
        notifier.context_menu(key, x, y);
        close_menu();
    };
    client->load();
}

void StatusTray::show_menu()
{
    if (!client || !client->loaded()) {
        return;
    }
    menu.set_rows(menu_rows(client->root(), open_submenus));
    if (menu.size() == 0) {
        close_menu();
        return;
    }
    if (want_open) {
        want_open = false;
        menu.open_at(menu_x, menu_top);
    }
}

void StatusTray::choose(const MenuRow& row, Time time)
{
    if (!client) {
        return;
    }
    if (row.submenu) {
        if (open_submenus.erase(row.id) == 0) {
            open_submenus.insert(row.id);
            client->open_submenu(row.id); // it may fill it now
        }
        show_menu();
        return;
    }
    client->click(row.id, static_cast<uint32_t>(time));
    close_menu();
}

} // namespace tiny::wm
