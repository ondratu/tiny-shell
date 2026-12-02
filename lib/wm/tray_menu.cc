#include "wm/tray_menu.h"

#include <algorithm>
#include <numeric>

#include "wm/dock.h"
#include "wm/shell_theme.h"
#include "x_util.h"

namespace tiny::wm {

TrayMenuItem::TrayMenuItem(int w, int h, const MenuRow& row_arg):
    tiny::LabelButton(w, h, row_arg.text), row(row_arg)
{
    name = "wm_tray_menu_item";
    is_disabled = !row.enabled;
}

TrayMenuItem::~TrayMenuItem()
{
    if (event_done) {
        disconnect(ButtonPress);
    }
}

void TrayMenuItem::set_events(long mask)
{
    tiny::LabelButton::set_events(ButtonPressMask | ButtonReleaseMask | mask);
    connect(ButtonPress, [this](const XEvent& e) { on_button_press(e); });
}

void TrayMenuItem::on_button_press(const XEvent& e) const
{
    if (on_wheel &&
        (e.xbutton.button == Button4 || e.xbutton.button == Button5)) {
        on_wheel(e.xbutton.button == Button4 ? -1 : 1);
    }
}

void TrayMenuItem::on_button_release(const XEvent& e, void*)
{
    if (row.enabled && is_hover && e.xbutton.button <= Button3 && on_choose) {
        on_choose(e.xbutton.time);
    }
}

TrayMenu::TrayMenu(): tiny::Popover(1, shell_theme.popup_item_height)
{
    name = "wm_tray_menu";
    set_style_override(&shell_theme.panel_widgets);
}

TrayMenu::~TrayMenu() = default;

void TrayMenu::set_rows(const std::vector<MenuRow>& rows)
{
    if (!is_realized) {
        return;
    }
    for (tiny::Widget* widget : order) {
        remove(widget);
    }
    order.clear();
    heights.clear();
    items.clear();
    lines.clear();

    const int padding = shell_theme.menu_padding;
    int widest = shell_theme.menu_width;
    for (const MenuRow& row : rows) {
        if (row.separator) {
            continue;
        }
        items.push_back(std::make_unique<TrayMenuItem>(
                1, shell_theme.popup_item_height, row));
        // measured in the font that it is drawn with
        items.back()->set_style_override(&shell_theme.panel_widgets);
        widest = std::max(widest, items.back()->text_width() +
                                          (2 + row.depth) * padding);
    }
    // a program can't make the menu wider than the screen
    content_width =
            screen.width > 0 ? std::min(widest, screen.width / 2) : widest;

    size_t next = 0;
    for (const MenuRow& row : rows) {
        if (row.separator) {
            lines.push_back(std::make_unique<DockLine>(
                    shell_theme.panel_separator, content_width,
                    shell_theme.dock_line));
            add(lines.back().get(), 0, 0);
            order.push_back(lines.back().get());
            heights.push_back(shell_theme.menu_separator);
            continue;
        }
        TrayMenuItem* item = items[next++].get();
        item->resize(content_width, shell_theme.popup_item_height);
        item->set_text_padding((1 + row.depth) * padding);
        item->set_border(0);
        item->on_choose = [this, item](Time time) {
            if (on_choose) {
                on_choose(item->get_row(), time);
            }
        };
        item->on_wheel = [this](int by) { scroll(by); };
        add(item, 0, 0);
        order.push_back(item);
        heights.push_back(shell_theme.popup_item_height);
    }
    arrange();
    if (is_maped) {
        for (tiny::Widget* widget : order) {
            widget->map_all();
        }
    }
}

void TrayMenu::arrange()
{
    const int total = std::accumulate(heights.begin(), heights.end(), 0);
    const int border = 2 * get_border();
    int room = screen.height > 0
                       ? screen.y + screen.height - anchor_top - border
                       : total;
    room = std::max(room, shell_theme.popup_item_height);

    // the last row that may be at the top: it and the ones below it fit
    size_t last_first = 0;
    int below = total;
    for (; last_first + 1 < order.size() && below > room; ++last_first) {
        below -= heights[last_first];
    }
    first = std::min(first, last_first);

    int top = -std::accumulate(
            heights.begin(),
            heights.begin() + static_cast<std::ptrdiff_t>(first), 0);
    for (size_t i = 0; i < order.size(); ++i) {
        const int offset = heights[i] == shell_theme.popup_item_height
                                   ? 0
                                   : (heights[i] - shell_theme.dock_line) / 2;
        XMoveWindow(display, order[i]->get_window(), 0, top + offset);
        top += heights[i];
    }
    // as high as the end of a scrolled menu, so the last row is at the bottom
    const int h = std::max(1, std::min(below, room));
    resize(content_width, h);
    width = content_width; // the server tells it later, left_edge() needs it
    height = h;
    if (is_maped) { // a wider one must not leave the screen
        XMoveWindow(display, window, left_edge(), anchor_top);
    }
}

int TrayMenu::left_edge() const
{
    const int outer = width + 2 * get_border();
    int left = anchor_x - outer / 2;
    if (screen.width > 0) {
        left = std::max(screen.x,
                        std::min(left, screen.x + screen.width - outer));
    }
    return left;
}

void TrayMenu::open_at(int x, int top)
{
    anchor_x = x;
    anchor_top = top;
    first = 0;
    arrange();
    popup(left_edge() + width / 2, anchor_top); // popup() centers it under x
}

void TrayMenu::scroll(int rows)
{
    const long long wanted = static_cast<long long>(first) + rows;
    first = static_cast<size_t>(std::max<long long>(wanted, 0));
    arrange();
}

void TrayMenu::unmap()
{
    const bool was_maped = is_maped;
    tiny::Popover::unmap();
    if (was_maped && on_hide) {
        on_hide();
    }
}

} // namespace tiny::wm
