#include "plugin/fader.h"

#include <algorithm>
#include <cmath>

#include "plugin/widgets.h"
#include "x_util.h"

namespace tiny::plugin {

namespace {

//! A balance nearer to the middle than this is the middle
constexpr double balance_snap = 0.07;

//! The radius of the knobs from the height of a line
int knob_radius(int line)
{
    return std::max(4, line / 3);
}

//! The width of the letter at an end of the slider of the balance
int end_width(int line)
{
    return line * 3 / 4;
}

void set_color(const FaderPaint& with, GC gc, uint32_t rgb)
{
    XSetForeground(with.display, gc, rgb);
}

void box(const FaderPaint& with, GC gc, int x, int y, int w, int h)
{
    if (w > 0 && h > 0) {
        XFillRectangle(with.display, with.target, gc, x, y, x_uint(w),
                       x_uint(h));
    }
}

void disc(const FaderPaint& with, GC gc, int x, int y, int radius)
{
    XFillArc(with.display, with.target, gc, x - radius, y - radius,
             x_uint(2 * radius), x_uint(2 * radius), 0, 360 * 64);
}

//! `text` in the middle of the box, shortened when it does not fit
void centered(const FaderPaint& with, uint32_t rgb, const Rect& at, int offset,
              const std::string& text)
{
    const std::string shown =
            tiny::fit_text(with.display, with.font, text, at.width);
    XGlyphInfo extents;
    XftTextExtentsUtf8(with.display, with.font,
                       reinterpret_cast<const FcChar8*>(shown.c_str()),
                       static_cast<int>(shown.size()), &extents);
    const int screen = XDefaultScreen(with.display);
    Visual* visual = XDefaultVisual(with.display, screen);
    const Colormap colormap = XDefaultColormap(with.display, screen);
    XRenderColor wanted;
    wanted.red = static_cast<unsigned short>(((rgb >> 16) & 0xFFU) * 257);
    wanted.green = static_cast<unsigned short>(((rgb >> 8) & 0xFFU) * 257);
    wanted.blue = static_cast<unsigned short>((rgb & 0xFFU) * 257);
    wanted.alpha = 0xFFFF;
    XftColor color;
    XftColorAllocValue(with.display, visual, colormap, &wanted, &color);
    XftDrawStringUtf8(
            with.draw, &color, with.font, at.x + (at.width - extents.xOff) / 2,
            at.y + offset +
                    (at.height + with.font->ascent - with.font->descent) / 2,
            reinterpret_cast<const FcChar8*>(shown.c_str()),
            static_cast<int>(shown.size()));
    XftColorFree(with.display, visual, colormap, &color);
}

//! The name; one that can be clicked has a small arrow down after it
void paint_name(const FaderPaint& with, GC gc, const PopupFader& fader,
                const Rect& at, int offset)
{
    const uint32_t color = fader.dim ? muted(with.fg, with.bg) : with.fg;
    if (fader.on_label < 0 || fader.dim) {
        centered(with, color, at, offset, fader.label);
        return;
    }
    const int half = std::max(3, at.height / 5);
    const int arrow = 2 * half + 4;
    const std::string shown = tiny::fit_text(with.display, with.font,
                                             fader.label, at.width - arrow);
    XGlyphInfo extents;
    XftTextExtentsUtf8(with.display, with.font,
                       reinterpret_cast<const FcChar8*>(shown.c_str()),
                       static_cast<int>(shown.size()), &extents);
    const int left = at.x + (at.width - extents.xOff - arrow) / 2;
    centered(with, color, {left, at.y, extents.xOff, at.height}, offset, shown);
    const int x = left + extents.xOff + 4;
    const int y = at.y + offset + (at.height - half) / 2;
    XPoint corners[3] = {
            {static_cast<short>(x), static_cast<short>(y)},
            {static_cast<short>(x + 2 * half), static_cast<short>(y)},
            {static_cast<short>(x + half), static_cast<short>(y + half)}};
    set_color(with, gc, color);
    XFillPolygon(with.display, with.target, gc, corners, 3, Convex,
                 CoordModeOrigin);
}

void paint_level(const FaderPaint& with, GC gc, const PopupFader& fader,
                 const Rect& at, int offset)
{
    const int line = with.font->ascent + with.font->descent;
    const int radius = knob_radius(line);
    const int middle = at.x + at.width / 2;
    const int track = std::max(4, radius);
    const int top = at.y + offset + radius;
    const int bottom = at.y + offset + at.height - radius;
    const int knob = knob_y(at, radius, fader.level) + offset;
    const bool weak = fader.dim || fader.muted;
    set_color(with, gc, mixed(with.bg, with.fg, 22));
    box(with, gc, middle - track / 2, top, track, bottom - top);
    disc(with, gc, middle, top, track / 2);
    disc(with, gc, middle, bottom, track / 2);
    set_color(with, gc, weak ? dimmed(with.fg, with.bg) : with.fg);
    box(with, gc, middle - track / 2, knob, track, bottom - knob);
    disc(with, gc, middle, bottom, track / 2);
    if (!fader.dim) {
        disc(with, gc, middle, knob, radius);
    }
}

void paint_balance(const FaderPaint& with, GC gc, const PopupFader& fader,
                   const Rect& at, int offset)
{
    const int line = with.font->ascent + with.font->descent;
    const int radius = knob_radius(line);
    const int end = end_width(line);
    const int middle = at.y + offset + at.height / 2;
    const uint32_t soft = muted(with.fg, with.bg);
    centered(with, soft, {at.x, at.y, end, at.height}, offset, "L");
    centered(with, soft, {at.x + at.width - end, at.y, end, at.height}, offset,
             "R");
    const int left = balance_x(at, line, -1);
    const int right = balance_x(at, line, 1);
    set_color(with, gc, mixed(with.bg, with.fg, 22));
    box(with, gc, left, middle - 2, right - left, 4);
    box(with, gc, (left + right) / 2, middle - radius, 1, 2 * radius);
    set_color(with, gc, fader.dim ? dimmed(with.fg, with.bg) : with.fg);
    disc(with, gc, balance_x(at, line, fader.balance.value_or(0)), middle,
         radius);
}

void paint_mute(const FaderPaint& with, GC gc, const PopupFader& fader,
                const Rect& at, int offset, int icon_size)
{
    if (fader.muted) { // a button that is pressed in
        set_color(with, gc, mixed(with.bg, with.fg, 30));
        box(with, gc, at.x, at.y + offset, at.width, at.height);
    }
    const std::string plain =
            fader.icon.empty() ? "audio-volume-high" : fader.icon;
    std::string crossed = fader.muted_icon;
    if (crossed.empty() && fader.icon.empty()) {
        crossed = "audio-volume-muted";
    }
    const bool strike = fader.muted && crossed.empty();
    const std::string& name = fader.muted && !strike ? crossed : plain;
    if (with.icons != nullptr && with.picture != None) {
        with.icons->compose(with.picture, name, icon_size,
                            fader.dim ? dimmed(with.fg, with.bg) : with.fg,
                            at.width, at.height, at.x, at.y + offset);
    }
    if (strike) {
        const int cx = at.x + at.width / 2;
        const int cy = at.y + offset + at.height / 2;
        const int half = icon_size / 2;
        XSetLineAttributes(with.display, gc, 4, LineSolid, CapRound, JoinRound);
        set_color(with, gc, mixed(with.bg, with.fg, 30));
        XDrawLine(with.display, with.target, gc, cx - half, cy - half,
                  cx + half, cy + half);
        XSetLineAttributes(with.display, gc, 2, LineSolid, CapRound, JoinRound);
        set_color(with, gc, with.fg);
        XDrawLine(with.display, with.target, gc, cx - half, cy - half,
                  cx + half, cy + half);
        XSetLineAttributes(with.display, gc, 0, LineSolid, CapButt, JoinMiter);
    }
}

} // namespace

const Rect& FaderPlace::part(FaderPart which) const
{
    switch (which) {
        case FaderPart::Level:
            return level;
        case FaderPart::Balance:
            return balance;
        case FaderPart::Mute:
            return mute;
        case FaderPart::Label:
            return label;
        case FaderPart::Row:
            break;
    }
    return column;
}

FaderSizes fader_sizes(int line, int icon_size, int name_width)
{
    FaderSizes out;
    out.line = line;
    out.icon_size = icon_size;
    out.column = std::max(name_width, 4 * icon_size) + line / 2;
    out.track = 6 * line;
    out.divider = line;
    return out;
}

namespace {

//! Where a column stands: the line of the faders, its x from the start of the
//! line and whether a divider is before it
struct Slot {
    int line = 0;
    int x = 0;
    bool divided = false;
};

//! The columns in lines no wider than `width`, as `per_line` of them at most
std::vector<Slot> slots_of(const std::vector<PopupFader>& faders,
                           const FaderSizes& sizes, int width, int per_line)
{
    std::vector<Slot> out;
    Slot next;
    int in_line = 0;
    for (const PopupFader& fader : faders) {
        next.divided = fader.divider && !out.empty();
        int room = next.divided && in_line > 0 ? sizes.divider : 0;
        if (in_line > 0 &&
            (in_line >= per_line || next.x + room + sizes.column > width)) {
            ++next.line;
            next.x = 0;
            in_line = 0;
            room = 0;
        }
        next.x += room;
        out.push_back(next);
        next.x += sizes.column;
        ++in_line;
    }
    return out;
}

} // namespace

std::vector<FaderPlace> place_faders(const std::vector<PopupFader>& faders,
                                     const FaderSizes& sizes, int left,
                                     int width, int top, int* height)
{
    std::vector<FaderPlace> out;
    const int fit = std::max(1, width / std::max(1, sizes.column));
    const std::vector<Slot> slots =
            slots_of(faders, sizes, width, std::min(fit, fader_columns));
    int widest = 0;
    for (const Slot& slot : slots) {
        widest = std::max(widest, slot.x + sizes.column);
    }
    const bool balance =
            std::any_of(faders.begin(), faders.end(), [](const PopupFader& f) {
                return f.balance.has_value();
            });
    const bool mute =
            std::any_of(faders.begin(), faders.end(),
                        [](const PopupFader& f) { return f.on_mute >= 0; });
    const int line = sizes.line;
    const int gap = line / 2;
    const int button = sizes.icon_size + 8;
    const int block = line + 2 + sizes.track + line + (balance ? line + 4 : 0) +
                      (mute ? button : 0) + gap;
    const int start = left + std::max(0, (width - widest) / 2);
    const int across = sizes.divider - gap; // more room for a line across
    int row = top;
    for (size_t i = 0; i < faders.size(); ++i) {
        const PopupFader& fader = faders[i];
        const Slot& slot = slots[i];
        FaderPlace at;
        if (i > 0 && slot.line != slots[i - 1].line) {
            row += block;
            if (slot.divided) {
                row += across;
                at.divider = {start, row - sizes.divider / 2, widest, 1};
            }
        }
        const int x = start + slot.x;
        int y = row;
        if (slot.divided && slot.x > 0) {
            at.divider = {x - (sizes.divider + 1) / 2, y, 1, block - gap};
        }
        at.column = {x, y, sizes.column, block - gap};
        at.label = {x + 2, y, sizes.column - 4, line};
        y += line + 2;
        at.level = {x, y, sizes.column, sizes.track};
        y += sizes.track;
        at.value = {x, y, sizes.column, line};
        y += line;
        if (balance) {
            if (fader.balance) {
                at.balance = {x + 4, y + 2, sizes.column - 8, line};
            }
            y += line + 4;
        }
        if (mute && fader.on_mute >= 0) {
            const int w = 2 * sizes.icon_size;
            at.mute = {x + (sizes.column - w) / 2, y, w, button};
        }
        out.push_back(at);
    }
    if (height != nullptr) {
        *height = faders.empty() ? 0 : row - top + block;
    }
    return out;
}

double level_at(const Rect& slider, int knob, int y)
{
    const int usable = std::max(1, slider.height - 2 * knob);
    const double level = 1.0 - static_cast<double>(y - slider.y - knob) /
                                       static_cast<double>(usable);
    return std::round(std::max(0.0, std::min(1.0, level)) * 100) / 100;
}

int knob_y(const Rect& slider, int knob, double level)
{
    const int usable = std::max(1, slider.height - 2 * knob);
    const double kept = level > 0 ? std::min(level, 1.0) : 0.0;
    return slider.y + knob + static_cast<int>(std::lround((1 - kept) * usable));
}

int balance_x(const Rect& slider, int line, double balance)
{
    const int inset = end_width(line) + knob_radius(line);
    const int usable = std::max(1, slider.width - 2 * inset);
    const double kept = std::max(-1.0, std::min(1.0, balance));
    return slider.x + inset +
           static_cast<int>(std::lround((kept + 1) / 2 * usable));
}

double balance_at(const Rect& slider, int line, int x)
{
    const int inset = end_width(line) + knob_radius(line);
    const int usable = std::max(1, slider.width - 2 * inset);
    double balance = 2.0 * static_cast<double>(x - slider.x - inset) /
                             static_cast<double>(usable) -
                     1.0;
    balance = std::max(-1.0, std::min(1.0, balance));
    if (std::fabs(balance) < balance_snap) {
        return 0;
    }
    return std::round(balance * 50) / 50;
}

std::string percent_text(double level)
{
    return std::to_string(std::lround(std::max(0.0, level) * 100)) + "%";
}

void paint_fader(const FaderPaint& with, const PopupFader& fader,
                 const FaderPlace& place, int offset, FaderPart lit)
{
    GC gc = XCreateGC(with.display, with.target, 0, nullptr);
    if (lit != FaderPart::Row) {
        const Rect& at = place.part(lit);
        set_color(with, gc, mixed(with.bg, with.fg, 16));
        box(with, gc, at.x, at.y + offset, at.width, at.height);
    }
    const uint32_t soft = muted(with.fg, with.bg);
    set_color(with, gc, mixed(with.bg, with.fg, 22));
    box(with, gc, place.divider.x, place.divider.y + offset,
        place.divider.width, place.divider.height);
    paint_name(with, gc, fader, place.label, offset);
    paint_level(with, gc, fader, place.level, offset);
    centered(with, soft, place.value, offset, percent_text(fader.level));
    if (place.balance.width > 0) {
        paint_balance(with, gc, fader, place.balance, offset);
    }
    if (place.mute.width > 0) {
        const int line = with.font->ascent + with.font->descent;
        paint_mute(with, gc, fader, place.mute, offset,
                   std::min(place.mute.height - 8, 2 * line));
    }
    XFreeGC(with.display, gc);
}

} // namespace tiny::plugin
