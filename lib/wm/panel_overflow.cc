#include "wm/panel_overflow.h"

#include <algorithm>

#include "wm/shell_theme.h"

namespace tiny::wm {

namespace {

const char* const title = "No room in the panel:";

} // namespace

OverflowList::OverflowList():
    tiny::Popover(shell_theme.menu_width, shell_theme.popup_item_height)
{
    name = "wm_overflowlist";
    set_style_override(&shell_theme.panel_widgets);
}

OverflowList::~OverflowList() = default;

void OverflowList::set_lines(const std::vector<std::string>& lines_arg)
{
    if (lines == lines_arg) {
        return;
    }
    lines = lines_arg;
    unmap();
    for (const auto& label : labels) {
        remove(label.get());
    }
    labels.clear(); // made again when the list opens
}

void OverflowList::fill()
{
    if (!labels.empty()) {
        return;
    }
    std::vector<std::string> all = {title};
    all.insert(all.end(), lines.begin(), lines.end());
    const int line = shell_theme.popup_item_height;
    int top = 0;
    for (const std::string& text : all) {
        labels.push_back(std::make_unique<tiny::Label>(
                get_width() - 2 * shell_theme.menu_padding, line, text));
        add(labels.back().get(), shell_theme.menu_padding, top);
        top += line;
    }
    resize(width, top);
    height = top; // the server tells it later
}

void OverflowList::open_under(int middle, int top, int left, int width_arg)
{
    fill();
    const int half = get_width() / 2;
    // popup() centers on x
    popup(std::max(left + half,
                   std::min(middle, left + width_arg - get_width() + half)),
          top - get_border());
}

OverflowButton::OverflowButton():
    tiny::LabelButton(shell_theme.panel, shell_theme.panel, "»")
{
    name = "wm_overflow";
    on_click.connect([this](const XEvent& e) { open_list(e); });
}

OverflowButton::~OverflowButton() = default;

void OverflowButton::realize(::Window parent_arg, int x, int y)
{
    if (is_realized) {
        return;
    }
    tiny::LabelButton::realize(parent_arg, x, y);
    XSetWindowBorderWidth(display, window, 0);
    list.realize(XDefaultRootWindow(display));
}

void OverflowButton::restyle()
{
    tiny::LabelButton::restyle();
    if (list.get_realized()) {
        list.restyle();
    }
}

void OverflowButton::set_area(int left, int width_arg)
{
    area_left = left;
    area_width = width_arg;
}

void OverflowButton::open_list(const XEvent& e)
{
    if (list.get_maped()) {
        return;
    }
    // under the button, wherever in it the click was
    list.open_under(e.xbutton.x_root - e.xbutton.x + width / 2,
                    e.xbutton.y_root - e.xbutton.y + height, area_left,
                    area_width);
}

} // namespace tiny::wm
