#include "wm/applications_menu.h"

#include <X11/Xft/Xft.h>
#include <X11/keysym.h>

#include <algorithm>

#include "wm/dock.h"
#include "wm/shell_theme.h"
#include "x_util.h"

namespace tiny::wm {

MenuList::MenuList(int icon):
    tiny::ListBox(1, 1, shell_theme.popup_item_height, icon)
{
    name = "menu_list";
}

void MenuList::set_events(long mask)
{
    tiny::ListBox::set_events(mask);
    connect(MotionNotify, [this](const XEvent& e) {
        on_motion_notify(e, nullptr);
        on_pointer(this, e);
    });
}

const tiny::Style& MenuList::get_style() const
{
    return shell_theme.panel_list;
}

void MenuList::set_size(int w, int h)
{
    resize(w, h);
    // the server tells the size later, the rows are counted now
    width = std::max(0, w);
    height = std::max(0, h);
}

ApplicationsMenu::ApplicationsMenu():
    tiny::Popover(1, 1), app_list(shell_theme.menu_icon)
{
    name = "wm_applications_menu";
    set_style_override(&shell_theme.panel_widgets);
    group_list.on_select.connect(
            [this](const XEvent&) { show_group(group_list.get_selected()); });
    group_list.on_pointer.connect(
            [this](const XEvent&) { keys_to_apps(false); });
    app_list.on_pointer.connect([this](const XEvent&) { keys_to_apps(true); });
    app_list.on_activate.connect([this](const XEvent&) { launch_selected(); });
}

ApplicationsMenu::~ApplicationsMenu()
{
    if (event_done) {
        disconnect(KeyPress);
    }
}

void ApplicationsMenu::realize(::Window parent_arg, int x, int y)
{
    if (is_realized) {
        return;
    }
    tiny::Popover::realize(parent_arg, x, y);
    line = std::make_unique<DockLine>(shell_theme.panel_separator,
                                      shell_theme.dock_line, 1);
    add(&group_list, 0, 0);
    add(line.get(), 0, 0);
    add(&app_list, 0, 0);
}

void ApplicationsMenu::set_events(long mask)
{
    tiny::Popover::set_events(mask | KeyPressMask);
    connect(KeyPress, [this](const XEvent& e) {
        press(XLookupKeysym(const_cast<XKeyEvent*>(&e.xkey), 0));
    });
}

void ApplicationsMenu::map_all()
{
    refresh();
    tiny::Popover::map_all();
}

tiny::Rect ApplicationsMenu::screen_area() const
{
    if (screen.width > 0 && screen.height > 0) {
        return screen;
    }
    XWindowAttributes attrs;
    if (is_realized && XGetWindowAttributes(display, parent, &attrs) != 0) {
        return {0, 0, attrs.width, attrs.height};
    }
    return {0, 0, 0, 0};
}

int ApplicationsMenu::text_width(const std::string& text) const
{
    XftFont* font = shell_theme.panel_list.get_font();
    if (font == nullptr) { // nothing to measure with
        return 0;
    }
    XGlyphInfo extents;
    XftTextExtentsUtf8(display, font,
                       reinterpret_cast<const FcChar8*>(text.c_str()),
                       static_cast<int>(text.size()), &extents);
    return extents.xOff;
}

void ApplicationsMenu::refresh()
{
    static const std::vector<xdg::Application> none;
    apps = list_applications ? &list_applications() : &none;
    groups = xdg::group_applications(
            *apps,
            list_favorites ? list_favorites() : std::vector<std::string>{});

    int longest_group = 0;
    size_t biggest = 0;
    for (const xdg::ApplicationGroup& group : groups) {
        longest_group = std::max(longest_group, text_width(group.name));
        biggest = std::max(biggest, group.apps.size());
    }
    int longest_app = 0;
    for (const xdg::Application& app : *apps) {
        longest_app = std::max(longest_app, text_width(app.entry.name));
    }

    const tiny::Rect area = screen_area();
    const int row = shell_theme.popup_item_height;
    const int fit =
            std::max(1, (area.height - shell_theme.panel) * 2 / 3 / row);
    const int rows = std::clamp(
            static_cast<int>(std::max(groups.size(), biggest)), 1, fit);
    const int padding = shell_theme.panel_list.padding_width;
    // the place of the icon between paddings (a list without icons keeps a
    // pixel), the text, its margin and the scroll bar
    const int around = padding + padding + shell_theme.menu_padding +
                       std::max(2, padding / 2);
    const int group_width = around + 1 + longest_group;
    const int app_width =
            std::clamp(around + shell_theme.menu_icon + longest_app,
                       shell_theme.menu_width,
                       std::max(shell_theme.menu_width, area.width / 3));
    const int menu_height = rows * row;
    const int gap = shell_theme.dock_line;

    group_list.set_size(group_width, menu_height);
    line->resize(gap, menu_height);
    XMoveWindow(display, line->get_window(), group_width, 0);
    app_list.set_size(app_width, menu_height);
    XMoveWindow(display, app_list.get_window(), group_width + gap, 0);
    resize(group_width + gap + app_width, menu_height);
    width = group_width + gap + app_width; // the server tells it later
    height = menu_height;

    group_list.set_items(groups.size(), [this](size_t group) {
        tiny::ListBox::Item item;
        item.text = groups[group].name;
        return item;
    });
    show_group(0);
    keys_to_apps(false);
}

tiny::ListBox::Item ApplicationsMenu::item_of(const xdg::Application& app)
{
    tiny::ListBox::Item item;
    item.text = app.entry.name;
    Icon icon;
    if (named_icon && !app.entry.icon.empty()) {
        icon = named_icon(app.entry.icon);
    }
    if (icon.picture == None && symbols != nullptr) {
        const SymbolicIcons::Icon& any = symbols->get(
                "application-x-executable", shell_theme.menu_icon,
                lighter(shell_theme.panel_list.get_fg(
                        static_cast<uint8_t>(tiny::Style::State::Normal))));
        icon = {any.picture, any.width, any.height};
    }
    item.icon = icon.picture;
    item.icon_width = icon.width;
    item.icon_height = icon.height;
    return item;
}

void ApplicationsMenu::keys_to_apps(bool to_apps)
{
    keys_in_apps = to_apps && app_list.get_count() > 0;
    app_list.set_selection_shown(keys_in_apps);
}

void ApplicationsMenu::show_group(size_t group)
{
    shown_group = group;
    const size_t count = group < groups.size() ? groups[group].apps.size() : 0;
    app_list.set_items(count, [this](size_t row) {
        return item_of((*apps)[groups[shown_group].apps[row]]);
    });
}

void ApplicationsMenu::launch_selected()
{
    if (shown_group >= groups.size() || app_list.get_count() == 0) {
        return;
    }
    const size_t row = app_list.get_selected();
    const std::string id = (*apps)[groups[shown_group].apps[row]].id;
    unmap();
    if (on_launch) {
        on_launch(id);
    }
}

void ApplicationsMenu::press(unsigned long keysym)
{
    MenuList& list = keys_in_apps ? app_list : group_list;
    switch (keysym) {
        case XK_Up:
            list.select_prev();
            break;
        case XK_Down:
            list.select_next();
            break;
        case XK_Page_Up:
            list.select_page(false);
            break;
        case XK_Page_Down:
            list.select_page(true);
            break;
        case XK_Home:
            list.select(0);
            break;
        case XK_End:
            list.select(list.get_count() > 0 ? list.get_count() - 1 : 0);
            break;
        case XK_Right:
            keys_to_apps(true);
            break;
        case XK_Left:
            keys_to_apps(false);
            break;
        case XK_Tab:
            keys_to_apps(!keys_in_apps);
            break;
        case XK_Return:
        case XK_KP_Enter:
            if (keys_in_apps) {
                launch_selected();
            } else {
                keys_to_apps(true);
            }
            break;
        case XK_Escape:
            unmap();
            break;
        default:
            break;
    }
}

} // namespace tiny::wm
