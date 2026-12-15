#include "wm/shell_theme.h"
#include "wm/panel.h"

#include <algorithm>
#include <tuple>

#include "wm/dock.h"

namespace tiny::wm {

namespace {

//! The number of the items that are always there and of the lines between
//! their groups
constexpr int main_menu_items = 9;
constexpr int main_menu_lines = 5;

} // namespace

MainMenu::MainMenu():
    tiny::Popover(shell_theme.menu_width,
                  shell_theme.popup_item_height * main_menu_items +
                          shell_theme.menu_separator * main_menu_lines),
    about(shell_theme.menu_width, shell_theme.popup_item_height,
          "About Tiny Shell"),
    settings(shell_theme.menu_width, shell_theme.popup_item_height, "Settings"),
    applications(shell_theme.menu_width, shell_theme.popup_item_height,
                 "Applications"),
    terminal(shell_theme.menu_width, shell_theme.popup_item_height, "Terminal"),
    force_quit(shell_theme.menu_width, shell_theme.popup_item_height,
               "Force Quit"),
    suspend(shell_theme.menu_width, shell_theme.popup_item_height, "Suspend"),
    hibernate(shell_theme.menu_width, shell_theme.popup_item_height,
              "Hibernate"),
    restart(shell_theme.menu_width, shell_theme.popup_item_height, "Restart"),
    shutdown(shell_theme.menu_width, shell_theme.popup_item_height, "Shutdown"),
    lock(shell_theme.menu_width, shell_theme.popup_item_height, "Lock Screen"),
    logout(shell_theme.menu_width, shell_theme.popup_item_height, "Logout")
{
    name = "wm_mainmenu";
    set_style_override(&shell_theme.panel_widgets);
}

MainMenu::~MainMenu() = default;

void MainMenu::realize(::Window parent_arg, int x, int y)
{
    if (is_realized) { // the items and the lines are made once
        return;
    }
    tiny::Popover::realize(parent_arg, x, y);

    for (int i = 0; i < main_menu_lines; ++i) {
        lines.push_back(std::make_unique<DockLine>(shell_theme.panel_separator,
                                                   shell_theme.menu_width,
                                                   shell_theme.dock_line));
        add(lines.back().get(), 0, 0);
    }
    for (tiny::LabelButton* item :
         {&about, &settings, &applications, &terminal, &force_quit, &suspend,
          &hibernate, &restart, &shutdown, &lock, &logout}) {
        item->set_text_padding(shell_theme.menu_padding);
        item->set_border(0);
        add(item, 0, 0);
    }
    arrange();
}

bool MainMenu::shown(const tiny::LabelButton& item) const
{
    return (&item != &suspend || has_suspend) &&
           (&item != &hibernate || has_hibernate);
}

void MainMenu::arrange()
{
    const std::vector<std::vector<tiny::LabelButton*>> groups = {
            {&about},
            {&settings},
            {&applications, &terminal},
            {&force_quit},
            {&suspend, &hibernate, &restart, &shutdown},
            {&lock, &logout}};
    const int separator = shell_theme.menu_separator;
    int top = 0;
    size_t line = 0;
    for (const auto& group : groups) {
        if (top > 0) { // the line is in the middle of the space between
            XMoveWindow(display, lines.at(line++)->get_window(), 0,
                        top + (separator - shell_theme.dock_line) / 2);
            top += separator;
        }
        for (tiny::LabelButton* item : group) {
            if (!shown(*item)) {
                item->unmap();
                continue;
            }
            XMoveWindow(display, item->get_window(), 0, top);
            if (is_maped) {
                item->map_all();
            }
            top += shell_theme.popup_item_height;
        }
    }
    resize(width, top);
    height = top; // the server tells it later
}

void MainMenu::map_all()
{
    tiny::Popover::map_all();
    for (tiny::LabelButton* item : {&suspend, &hibernate}) {
        if (!shown(*item)) {
            item->unmap();
        }
    }
    if (on_open) {
        on_open();
    }
}

void MainMenu::set_sleep_items(bool with_suspend, bool with_hibernate)
{
    has_suspend = with_suspend;
    has_hibernate = with_hibernate;
    if (is_realized) {
        arrange();
    } else {
        height = shell_theme.popup_item_height *
                         (main_menu_items + (has_suspend ? 1 : 0) +
                          (has_hibernate ? 1 : 0)) +
                 shell_theme.menu_separator * main_menu_lines;
    }
}

namespace {

//! The logo is three fifths of the height of the panel
int logo_size(int panel_height)
{
    return panel_height * 3 / 5;
}

} // namespace

LogoButton::LogoButton(int w, int h, const std::string& text_arg):
    tiny::MenuButton(w, h, text_arg)
{
    name = "logo_button";
}

LogoButton::~LogoButton() = default;

bool LogoButton::has_logo() const
{
    // get() remembers the answer, also for an icon that is not there
    return icons != nullptr &&
           icons->get("start-here", logo_size(height), 0).picture != None;
}

void LogoButton::restyle()
{
    tiny::MenuButton::restyle();
    if (is_realized && is_maped) {
        on_expose(XEvent(), nullptr);
    }
}

void LogoButton::on_expose(const XEvent& e, void* data)
{
    if (!has_logo()) {
        return tiny::MenuButton::on_expose(e, data);
    }
    const uint8_t state = get_theme_state();
    XSetWindowBackground(display, window, get_style().get_bg(state));
    XClearWindow(display, window);
    icons->draw(window, "start-here", logo_size(height),
                get_style().get_fg(state), width, height);
}

Panel::Panel():
    tiny::Box(tiny::Box::Type::Horizontal, 0, shell_theme.panel),
    logo(shell_theme.panel_app_width, shell_theme.panel, "Main Menu"),
    applications(shell_theme.panel_app_width, shell_theme.panel, "Applications")
{
    name = "wm_panel";
    set_style_override(&shell_theme.panel_widgets);
}

Panel::~Panel() = default;

void Panel::realize(::Window root, int x, int y)
{
    XWindowAttributes attrs;
    XGetWindowAttributes(display, root, &attrs);

    resize(attrs.width, height);

    tiny::Box::realize(root, x, y);

    menu_main.realize(root);

    if (logo.has_logo()) { // a square with the logo instead of the text
        const int icon = logo_size(height);
        logo.resize(icon * 2, height); // half of the icon at both sides
    }
    push_start(&logo);
    if (logo.has_logo()) {
        XSetWindowBorderWidth(display, logo.get_window(), 0);
    }

    logo.set_popover(&menu_main);
    logo.set_popover_left(true); // the menu starts at the edge of the screen

    menu_applications.realize(root);
    // as wide as its text and the margins of an item of a menu
    applications.set_style_override(&shell_theme.panel_widgets);
    if (shell_theme.panel_widgets.get_font() != nullptr) {
        applications.resize(applications.text_width() +
                                    2 * shell_theme.menu_padding,
                            height);
    }
    applications.set_popover(&menu_applications);
    applications.set_popover_left(true);
}

void Panel::map_all()
{
    // Not Container::map_all(): that would map the hidden applets too
    // NOLINTNEXTLINE(bugprone-parent-virtual-call)
    Widget::map_all();
    for (tiny::Widget* child : children) {
        const auto applet = std::find_if(
                applets.begin(), applets.end(),
                [child](const Applet& a) { return a.widget == child; });
        const bool out = child == &more ? !overflowing
                                        : applet != applets.end() && !applet->x;
        if (!out) {
            child->map_all();
        }
    }
}

void Panel::remove(tiny::Widget* widget)
{
    applets.erase(std::remove_if(applets.begin(), applets.end(),
                                 [widget](const Applet& a) {
                                     return a.widget == widget;
                                 }),
                  applets.end());
    tiny::Box::remove(widget);
    arrange();
}

void Panel::set_applications_menu(bool shown)
{
    if (!is_realized) {
        return error("tiny::wm::Panel must be realized");
    }
    if (shown == applications_shown) {
        return;
    }
    applications_shown = shown;
    if (!shown) {
        menu_applications.unmap();
        applications.unmap();
        remove(&applications);
        return;
    }
    const bool first = !applications.get_realized();
    push_start(&applications); // after the logo
    if (first) {
        XSetWindowBorderWidth(display, applications.get_window(), 0);
    }
    if (is_maped) {
        applications.map_all();
    }
    arrange();
}

void Panel::place(const tiny::Rect& monitor)
{
    if (!is_realized) {
        return;
    }
    resize(monitor.width, height);
    // the server tells the size later, and another call can come before
    width = monitor.width;
    XMoveWindow(display, window, monitor.x, monitor.y);
    menu_applications.set_screen(monitor);
    more.set_area(monitor.x, monitor.width);
    arrange();
}

void Panel::set_clock_position(ClockPosition position)
{
    clock_position = position;
    arrange();
}

void Panel::add_applet(tiny::Widget* applet, PanelGroup group, int rank,
                       const std::string& label,
                       std::function<void()> on_no_place)
{
    if (!is_realized) {
        return error("tiny::wm::Panel must be realized");
    }
    if (applet == nullptr || applet->get_realized()) { // null, or added already
        return error("tiny::wm::Panel: wrong applet");
    }
    const auto after = std::find_if(
            applets.begin(), applets.end(), [group, rank](const Applet& a) {
                return std::tie(group, rank) < std::tie(a.group, a.rank);
            });
    applets.insert(after, {applet, group, rank, label, std::move(on_no_place)});
    add(applet);
    arrange();
}

void Panel::set_applet_shown(const tiny::Widget* applet, bool shown)
{
    for (Applet& a : applets) {
        if (a.widget == applet) {
            a.shown = shown;
        }
    }
    arrange();
}

bool Panel::has_place(const tiny::Widget* applet) const
{
    return std::any_of(
            applets.begin(), applets.end(),
            [applet](const Applet& a) { return a.widget == applet && a.x; });
}

std::vector<std::string> Panel::left_out() const
{
    std::vector<std::string> lines;
    size_t tray = 0;
    for (const Applet& a : applets) {
        if (!a.shown || a.x) {
            continue;
        }
        if (a.group == PanelGroup::Tray) {
            ++tray;
        } else if (!a.label.empty() &&
                   std::find(lines.begin(), lines.end(), a.label) ==
                           lines.end()) { // a plugin with more widgets
            lines.push_back(a.label);
        }
    }
    if (tray > 0) {
        lines.push_back("Tray icons: " + std::to_string(tray));
    }
    return lines;
}

void Panel::arrange()
{
    if (!is_realized) {
        return;
    }
    std::vector<PanelItem> items;
    for (const Applet& a : applets) {
        if (a.shown) {
            items.push_back({a.group, a.widget->get_width()});
        }
    }
    const PanelPlaces places = layout_panel(width, get_start_offset(), items,
                                            clock_position, more.get_width());
    size_t item = 0;
    for (Applet& a : applets) {
        a.x = a.shown ? places.x[item++] : std::nullopt;
        if (!a.x) {
            a.widget->unmap();
            if (a.on_no_place) {
                a.on_no_place();
            }
            continue;
        }
        XMoveWindow(display, a.widget->get_window(), *a.x, 0);
        if (is_maped && !a.widget->get_maped()) {
            a.widget->map_all();
        }
    }
    overflowing = places.more_x.has_value();
    more.list.set_lines(left_out());
    if (!overflowing) {
        more.list.unmap();
        more.unmap();
        return;
    }
    if (!more.get_realized()) { // made when it is needed the first time
        add(&more);
    }
    XMoveWindow(display, more.get_window(), *places.more_x, 0);
    if (is_maped && !more.get_maped()) {
        more.map_all();
    }
}

} // namespace tiny::wm
