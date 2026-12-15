#include "wm/calendar.h"

#include <algorithm>

#include "wm/shell_theme.h"

namespace tiny::wm {

namespace {

constexpr double date_scale = 1.5;
constexpr int name_padding = 4;       //!< at both sides of a name of a day
constexpr uint32_t accent = 0x3584E4; //!< the blue of the marks of the shell

//! The text without the blanks around it (`%e` pads a day with a blank)
std::string trimmed(const std::string& text)
{
    const size_t first = text.find_first_not_of(' ');
    return first == std::string::npos ? "" : text.substr(first);
}

//! The width of the text in the font, in pixels
int text_extent(XftFont* font, const std::string& text)
{
    XGlyphInfo extents;
    XftTextExtentsUtf8(tiny::get_display(), font,
                       reinterpret_cast<const FcChar8*>(text.c_str()),
                       static_cast<int>(text.size()), &extents);
    return extents.xOff;
}

//! The width of a column and of the contents of the window. A name of a day
//! (`Mon`, `pondělí`) and the date of today, which is bigger, must fit.
struct Sizes {
    int cell;
    int inner;
};

Sizes measure(const CalendarDate& today, WeekStart start)
{
    int cell = shell_theme.popup_item_height;
    int date = 0;
    if (XftFont* font = shell_theme.panel_widgets.get_font()) {
        for (const std::string& day : day_names(start)) {
            cell = std::max(cell, text_extent(font, day) + 2 * name_padding);
        }
        date = static_cast<int>(text_extent(font, trimmed(format_date(
                                                          "%e %B %Y", today))) *
                                date_scale) +
               2 * name_padding;
    }
    return {cell, std::max(7 * cell, date)};
}

} // namespace

DayLabel::DayLabel(int width_arg, int height_arg):
    tiny::Label(width_arg, height_arg)
{
    set_align(Align::Center);
}

DayLabel::~DayLabel() = default;

void DayLabel::on_expose(const XEvent& e, void* data)
{
    if (!is_selected) {
        tiny::Label::on_expose(e, data);
        return;
    }
    const int screen = XDefaultScreen(display);
    Visual* visual = XDefaultVisual(display, screen);
    const Colormap colormap = XDefaultColormap(display, screen);
    XftFont* font = get_style().get_font();

    XftColor color;
    XftColorAllocName(display, visual, colormap, "#FFFFFF", &color);
    XftDraw* draw = XftDrawCreate(display, window, visual, colormap);
    XSetWindowBackground(display, window, accent);
    XClearWindow(display, window);
    XftDrawStringUtf8(draw, &color, font, (width - text_width()) / 2,
                      (height + font->ascent - font->descent) / 2,
                      reinterpret_cast<const FcChar8*>(get_text().c_str()),
                      static_cast<int>(get_text().size()));
    XftDrawDestroy(draw);
    XftColorFree(display, visual, colormap, &color);
}

void DayLabel::mark(bool today, bool dimmed)
{
    if (is_selected == today && is_disabled == dimmed) {
        return;
    }
    is_selected = today;
    is_disabled = dimmed;
    restyle();
}

CalendarPopup::CalendarPopup(const CalendarDate& today_arg,
                             WeekStart start_arg):
    tiny::Popover(measure(today_arg, start_arg).inner +
                          2 * shell_theme.menu_padding,
                  /* set by realize() */ 1),
    today(today_arg),
    shown{today_arg.year, today_arg.month, 1},
    start(start_arg)
{
    name = "wm_calendar";
    set_style_override(&shell_theme.panel_widgets);
}

CalendarPopup::~CalendarPopup() = default;

void CalendarPopup::realize(::Window parent_arg, int x, int y)
{
    if (is_realized) {
        return;
    }
    tiny::Popover::realize(parent_arg, x, y);

    const int line = shell_theme.popup_item_height;
    const int pad = shell_theme.menu_padding;
    const auto [cell, inner] = measure(today, start);
    const int grid = pad + (inner - 7 * cell) / 2; //!< the left of the grid
    int top = pad / 2;

    weekday = std::make_unique<tiny::Label>(inner, line,
                                            format_date("%A", today));
    add(weekday.get(), pad, top);
    top += line;
    date = std::make_unique<tiny::Label>(
            inner, line * 3 / 2, trimmed(format_date("%e %B %Y", today)));
    date->set_font_scale(date_scale);
    add(date.get(), pad, top);
    top += line * 3 / 2 + pad;

    previous = std::make_unique<tiny::LabelButton>(cell, line, "\xE2\x80\xB9");
    previous->set_border(0);
    previous->on_click.connect([this](const XEvent&) { step_month(-1); });
    add(previous.get(), grid, top);
    month = std::make_unique<tiny::Label>(5 * cell, line);
    month->set_align(tiny::Label::Align::Center);
    add(month.get(), grid + cell, top);
    next = std::make_unique<tiny::LabelButton>(cell, line, "\xE2\x80\xBA");
    next->set_border(0);
    next->on_click.connect([this](const XEvent&) { step_month(1); });
    add(next.get(), grid + 6 * cell, top);
    top += line;

    int column = 0;
    for (const std::string& day : day_names(start)) {
        headings.push_back(std::make_unique<tiny::Label>(cell, line, day));
        headings.back()->set_align(tiny::Label::Align::Center);
        add(headings.back().get(), grid + column++ * cell, top);
    }
    top += line;

    for (size_t i = 0; i < CalendarMonth::weeks * 7; ++i) {
        days.push_back(std::make_unique<DayLabel>(cell, line));
        add(days.back().get(), grid + static_cast<int>(i % 7) * cell,
            top + static_cast<int>(i / 7) * line);
    }
    top += static_cast<int>(CalendarMonth::weeks) * line + pad / 2;
    resize(width, top);
    height = top; // the server tells it later

    fill_grid();
}

void CalendarPopup::fill_grid()
{
    month->set_text(format_date("%OB %Y", shown));
    const CalendarMonth grid =
            make_month(shown.year, shown.month, start, today);
    is_today.assign(days.size(), false);
    for (size_t i = 0; i < days.size(); ++i) {
        const CalendarCell& cell = grid.cells[i / 7][i % 7];
        days[i]->set_text(std::to_string(cell.day));
        days[i]->mark(cell.today, !cell.in_month);
        is_today[i] = cell.today;
    }
}

void CalendarPopup::step_month(int delta)
{
    shown = shift_month(shown.year, shown.month, delta);
    if (is_realized) {
        fill_grid();
    }
}

void CalendarPopup::open_under(int middle, int top)
{
    const int screen = XDisplayWidth(display, XDefaultScreen(display));
    const int half = get_width() / 2;
    const int whole = get_width() + 2 * get_border();
    const int left = std::clamp(middle - half, 0, std::max(0, screen - whole));
    popup(left + half, top - get_border()); // popup() centers on x
}

int CalendarPopup::column_width() const
{
    return measure(today, start).cell;
}

std::string CalendarPopup::weekday_text() const
{
    return weekday ? weekday->get_text() : "";
}

std::string CalendarPopup::date_text() const
{
    return date ? date->get_text() : "";
}

std::string CalendarPopup::month_text() const
{
    return month ? month->get_text() : "";
}

std::vector<std::string> CalendarPopup::heading_texts() const
{
    std::vector<std::string> rv;
    rv.reserve(headings.size());
    for (const auto& label : headings) {
        rv.push_back(label->get_text());
    }
    return rv;
}

std::vector<std::string> CalendarPopup::day_texts() const
{
    std::vector<std::string> rv;
    rv.reserve(days.size());
    for (const auto& label : days) {
        rv.push_back(label->get_text());
    }
    return rv;
}

std::vector<std::string> CalendarPopup::today_texts() const
{
    std::vector<std::string> rv;
    for (size_t i = 0; i < days.size(); ++i) {
        if (is_today[i]) {
            rv.push_back(days[i]->get_text());
        }
    }
    return rv;
}

} // namespace tiny::wm
