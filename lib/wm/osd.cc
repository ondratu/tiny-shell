#include "wm/osd.h"

#include <X11/extensions/shape.h>

#include <algorithm>
#include <cmath>

#include "wm/shell_theme.h"
#include "x_util.h"

namespace tiny::wm {

OsdLayout osd_layout(const OsdContent& content, int panel, int text)
{
    OsdLayout out;
    out.height = panel * 8 / 5;
    const int pad = out.height / 3;
    const bool has_icon = !content.icon.empty() || !content.icon_under.empty();
    out.icon_size = has_icon ? panel * 4 / 5 : 0;
    out.icon_x = pad * 3 / 2;
    const bool more = content.level || text > 0; // something after the icon
    int x = out.icon_x + (has_icon ? out.icon_size + (more ? pad : 0) : 0);
    if (content.level) {
        out.bar_x = x;
        out.bar_width = panel * 6;
        out.bar_height = std::max(4, panel / 5);
        x += out.bar_width + (text > 0 ? pad : 0);
    }
    out.text_x = x;
    out.width = x + text + out.icon_x;
    if (!more) { // only the icon: a round one
        out.width = out.height;
        out.icon_x = (out.width - out.icon_size) / 2;
    }
    return out;
}

tiny::Rect osd_place(const tiny::Rect& area, int width, int height, int margin)
{
    return {area.x + (area.width - width) / 2,
            area.y + std::max(0, area.height - height - margin), width, height};
}

int osd_filled(int width, double level)
{
    if (!(level > 0)) { // also what is not a number
        return 0;
    }
    return static_cast<int>(std::lround(width * std::min(level, 1.0)));
}

namespace {

//! A rectangle with round ends (a pill), in the color of the GC
void fill_pill(::Display* display, Drawable target, GC gc, int x, int y,
               int width, int height)
{
    if (width <= 0 || height <= 0) {
        return;
    }
    const int d = std::min(width, height);
    const unsigned side = tiny::x_uint(d);
    XFillArc(display, target, gc, x, y, side, side, 0, 360 * 64);
    XFillArc(display, target, gc, x + width - d, y + height - d, side, side, 0,
             360 * 64);
    if (width > d) {
        XFillRectangle(display, target, gc, x + d / 2, y,
                       tiny::x_uint(width - d), tiny::x_uint(height));
    } else if (height > d) {
        XFillRectangle(display, target, gc, x, y + d / 2, tiny::x_uint(width),
                       tiny::x_uint(height - d));
    }
}

int extent(::Display* display, XftFont* font, const std::string& text)
{
    XGlyphInfo extents;
    XftTextExtentsUtf8(display, font,
                       reinterpret_cast<const FcChar8*>(text.c_str()),
                       static_cast<int>(text.size()), &extents);
    return extents.xOff;
}

//! The longest text that is measured, in bytes: far more than a screen shows,
//! and the width of a longer one would not fit in the numbers of Xft
constexpr size_t text_limit = 400;

//! `text` cut to `text_limit` bytes, between two characters of UTF-8
std::string bounded(const std::string& text)
{
    if (text.size() <= text_limit) {
        return text;
    }
    size_t end = text_limit;
    while (end > 0 &&
           (static_cast<unsigned char>(text[end]) & 0xC0U) == 0x80U) {
        --end;
    }
    return text.substr(0, end);
}

//! Halfway between the two colors
uint32_t halfway(uint32_t a, uint32_t b)
{
    return ((a & 0xFEFEFEU) >> 1U) + ((b & 0xFEFEFEU) >> 1U);
}

} // namespace

Osd::Osd(Timers& timers_arg, SymbolicIcons* icons_arg):
    tiny::Widget(1, 1), timers(timers_arg), icons(icons_arg)
{
    name = "wm_osd";
    set_style_override(&shell_theme.panel_widgets);
}

Osd::~Osd()
{
    timers.cancel(timer);
}

void Osd::realize(::Window root, int x, int y)
{
    Widget::realize(root, x, y);
    // not a window of a program: the manager leaves it alone
    XSetWindowAttributes attrs;
    attrs.override_redirect = True;
    XChangeWindowAttributes(display, window, CWOverrideRedirect, &attrs);
}

void Osd::show(const OsdContent& content, const tiny::Rect& area,
               std::chrono::milliseconds time)
{
    if (!is_realized) {
        return error("tiny::wm::Osd must be realized");
    }
    shown = content;
    shown.text = bounded(shown.text);
    XftFont* font = get_style().get_font();
    int text = 0;
    if (!shown.text.empty()) {
        // the room that is left beside the other parts of the widest display
        const int others = osd_layout(shown, shell_theme.panel, 1).width;
        const int room = std::max(0, area.width - others);
        shown.text = tiny::fit_text(display, font, shown.text, room);
        text = extent(display, font, shown.text);
        // the room of "100 %", so the display keeps its size on the way
        if (shown.level) {
            text = std::max(text, extent(display, font, "100 %"));
        }
    }
    layout = osd_layout(shown, shell_theme.panel, text);
    const tiny::Rect at = osd_place(area, layout.width, layout.height,
                                    shell_theme.panel * 2 / 3);
    XMoveResizeWindow(display, window, at.x, at.y, tiny::x_dim(at.width),
                      tiny::x_dim(at.height));
    // the server tells the size later, the drawing needs it now
    width = at.width;
    height = at.height;
    shape();
    draw();
    map();
    XRaiseWindow(display, window);

    timers.cancel(timer);
    timer = timers.after(time, [this] { unmap(); });
}

void Osd::hide()
{
    timers.cancel(timer);
    unmap();
}

void Osd::raise()
{
    if (is_maped) {
        XRaiseWindow(display, window);
    }
}

void Osd::shape()
{
    int event_base = 0;
    int error_base = 0;
    if (XShapeQueryExtension(display, &event_base, &error_base) == 0) {
        return;
    }
    const Pixmap mask = XCreatePixmap(display, window, tiny::x_dim(width),
                                      tiny::x_dim(height), 1);
    GC gc = XCreateGC(display, mask, 0, nullptr);
    XSetForeground(display, gc, 0);
    XFillRectangle(display, mask, gc, 0, 0, tiny::x_dim(width),
                   tiny::x_dim(height));
    XSetForeground(display, gc, 1);
    fill_pill(display, mask, gc, 0, 0, width, height);
    XShapeCombineMask(display, window, ShapeBounding, 0, 0, mask, ShapeSet);
    // nothing of it takes the pointer
    XShapeCombineRectangles(display, window, ShapeInput, 0, 0, nullptr, 0,
                            ShapeSet, Unsorted);
    XFreeGC(display, gc);
    XFreePixmap(display, mask);
}

void Osd::draw()
{
    const uint8_t state = get_theme_state();
    const Style& style = get_style();
    const uint32_t fg = style.get_fg(state);
    const uint32_t bg = style.get_bg(state);
    const int screen = XDefaultScreen(display);
    const Pixmap picture = XCreatePixmap(
            display, window, tiny::x_dim(width), tiny::x_dim(height),
            static_cast<unsigned>(XDefaultDepth(display, screen)));
    GC gc = XCreateGC(display, picture, 0, nullptr);
    XSetForeground(display, gc, bg);
    XFillRectangle(display, picture, gc, 0, 0, tiny::x_dim(width),
                   tiny::x_dim(height));

    const XRenderPictFormat* format =
            XRenderFindVisualFormat(display, XDefaultVisual(display, screen));
    if (layout.icon_size > 0 && icons != nullptr && format != nullptr) {
        const Picture target =
                XRenderCreatePicture(display, picture, format, 0, nullptr);
        if (!shown.icon_under.empty()) {
            icons->compose(target, shown.icon_under, layout.icon_size,
                           halfway(fg, bg), layout.icon_size, height,
                           layout.icon_x);
        }
        if (!shown.icon.empty()) {
            icons->compose(target, shown.icon, layout.icon_size, fg,
                           layout.icon_size, height, layout.icon_x);
        }
        XRenderFreePicture(display, target);
    }
    if (shown.level) {
        const int top = (height - layout.bar_height) / 2;
        XSetForeground(display, gc, halfway(halfway(fg, bg), bg));
        fill_pill(display, picture, gc, layout.bar_x, top, layout.bar_width,
                  layout.bar_height);
        XSetForeground(display, gc, fg);
        fill_pill(display, picture, gc, layout.bar_x, top,
                  osd_filled(layout.bar_width, *shown.level),
                  layout.bar_height);
    }
    if (!shown.text.empty()) {
        XftFont* font = style.get_font();
        Visual* visual = XDefaultVisual(display, screen);
        const Colormap colormap = XDefaultColormap(display, screen);
        XftColor color;
        XftColorAllocName(display, visual, colormap,
                          style.get_xft_fg(state).data(), &color);
        XftDraw* ink = XftDrawCreate(display, picture, visual, colormap);
        XftDrawStringUtf8(ink, &color, font, layout.text_x,
                          (height + font->ascent - font->descent) / 2,
                          reinterpret_cast<const FcChar8*>(shown.text.c_str()),
                          static_cast<int>(shown.text.size()));
        XftDrawDestroy(ink);
        XftColorFree(display, visual, colormap, &color);
    }
    XFreeGC(display, gc);
    XSetWindowBackgroundPixmap(display, window, picture);
    XClearWindow(display, window);
    XFreePixmap(display, picture); // the server keeps it for the window
}

} // namespace tiny::wm
