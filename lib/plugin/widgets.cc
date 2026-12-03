#include "plugin/widgets.h"

#include <fontconfig/fontconfig.h>

#include <X11/keysym.h>

#include <algorithm>
#include <cmath>

#include "display.h"
#include "wm/shell_theme.h"
#include "x_util.h"

namespace tiny::plugin {

namespace {

int extent(::Display* display, XftFont* font, const std::string& text)
{
    XGlyphInfo extents;
    XftTextExtentsUtf8(display, font,
                       reinterpret_cast<const FcChar8*>(text.c_str()),
                       static_cast<int>(text.size()), &extents);
    return extents.xOff;
}

//! A color for the text from the style, to draw with Xft
struct Ink {
    Ink(::Display* display_arg, uint32_t rgb): display(display_arg)
    {
        const int screen = XDefaultScreen(display);
        visual = XDefaultVisual(display, screen);
        colormap = XDefaultColormap(display, screen);
        XRenderColor wanted;
        wanted.red = static_cast<unsigned short>(((rgb >> 16) & 0xFFU) * 257);
        wanted.green = static_cast<unsigned short>(((rgb >> 8) & 0xFFU) * 257);
        wanted.blue = static_cast<unsigned short>((rgb & 0xFFU) * 257);
        wanted.alpha = 0xFFFF;
        XftColorAllocValue(display, visual, colormap, &wanted, &color);
    }

    Ink(const Ink&) = delete;
    Ink& operator=(const Ink&) = delete;

    ~Ink() { XftColorFree(display, visual, colormap, &color); }

    ::Display* display;
    Visual* visual = nullptr;
    Colormap colormap = 0;
    XftColor color;
};

void text_at(XftDraw* draw, const Ink& ink, XftFont* font, int x, int top,
             int height, const std::string& text)
{
    XftDrawStringUtf8(draw, &ink.color, font, x,
                      top + (height + font->ascent - font->descent) / 2,
                      reinterpret_cast<const FcChar8*>(text.c_str()),
                      static_cast<int>(text.size()));
}

//! A filled rectangle (Xft wants unsigned sizes)
void fill_rect(XftDraw* draw, const XftColor& color, int x, int y, int w, int h)
{
    XftDrawRect(draw, &color, x, y, static_cast<unsigned>(std::max(w, 0)),
                static_cast<unsigned>(std::max(h, 0)));
}

//! The field of a row: a frame and the text in it, with the cursor when the
//! field has the keys. The end of the text is what is shown when it is longer
//! than the field.
void paint_field(::Display* display, XftDraw* draw, const Ink& ink,
                 const Ink& faint, XftFont* font, int field_width, int right,
                 int top, int height, bool focus, std::string text,
                 size_t cursor)
{
    const int fx = right - field_width;
    const int fy = top + 1;
    const int fh = height - 2;
    for (const Rect& edge :
         {Rect{fx, fy, field_width, 1}, Rect{fx, fy + fh - 1, field_width, 1},
          Rect{fx, fy, 1, fh}, Rect{fx + field_width - 1, fy, 1, fh}}) {
        fill_rect(draw, faint.color, edge.x, edge.y, edge.width, edge.height);
    }
    while (!text.empty() && extent(display, font, text) > field_width - 8) {
        size_t drop = 1;
        while (drop < text.size() &&
               (static_cast<unsigned char>(text[drop]) & 0xC0U) == 0x80U) {
            ++drop;
        }
        text.erase(0, drop);
        cursor = cursor > drop ? cursor - drop : 0;
    }
    text_at(draw, ink, font, fx + 4, fy, fh, text);
    if (focus) {
        const int x = fx + 4 + extent(display, font, text.substr(0, cursor));
        fill_rect(draw, ink.color, x, fy + 3, 1, fh - 6);
    }
}

XftFont* scaled_font(::Display* display, const XftFont* base, double factor)
{
    FcPattern* pattern = FcPatternDuplicate(base->pattern);
    double pixels = 0;
    if (pattern == nullptr || FcPatternGetDouble(pattern, FC_PIXEL_SIZE, 0,
                                                 &pixels) != FcResultMatch) {
        if (pattern != nullptr) {
            FcPatternDestroy(pattern);
        }
        return nullptr;
    }
    FcPatternDel(pattern, FC_PIXEL_SIZE);
    FcPatternDel(pattern, FC_SIZE);
    FcPatternAddDouble(pattern, FC_PIXEL_SIZE, pixels * factor);
    return XftFontOpenPattern(display, pattern); // takes the pattern
}

} // namespace

PanelFont::~PanelFont()
{
    close();
}

void PanelFont::close()
{
    // the font of a display that is closed is closed with it
    if (small != nullptr && Display::live_serial() == serial) {
        XftFontClose(opened_on, small);
    }
    small = nullptr;
}

XftFont* PanelFont::get(::Display* display, XftFont* from)
{
    if (from == nullptr) {
        return nullptr;
    }
    if (from != base || display != opened_on ||
        Display::live_serial() != serial) {
        close();
        base = from;
        opened_on = display;
        serial = Display::live_serial();
        small = scaled_font(display, from, factor);
    }
    return small != nullptr ? small : from;
}

int panel_text_width(::Display* display, int padding, XftFont* font,
                     const std::string& text, const std::string& sample)
{
    return std::max(extent(display, font, text),
                    extent(display, font, sample)) +
           2 * padding;
}

int ItemIcon::size_for(int height)
{
    return height * 3 / 5;
}

int ItemIcon::width_for(int height) const
{
    if (!room) {
        return 0;
    }
    const int size = size_for(height);
    return size + std::max(3, size / 4);
}

uint32_t mixed(uint32_t base, uint32_t towards, int percent)
{
    uint32_t out = 0;
    for (const unsigned shift : {16U, 8U, 0U}) {
        const auto a = static_cast<int>((base >> shift) & 0xFFU);
        const auto b = static_cast<int>((towards >> shift) & 0xFFU);
        out |= static_cast<uint32_t>((a * (100 - percent) + b * percent + 50) /
                                     100)
               << shift;
    }
    return out;
}

uint32_t dimmed(uint32_t foreground, uint32_t background)
{
    uint32_t out = 0;
    for (const unsigned shift : {16U, 8U, 0U}) {
        const uint32_t a = (foreground >> shift) & 0xFFU;
        const uint32_t b = (background >> shift) & 0xFFU;
        out |= ((a + b + 1) / 2) << shift;
    }
    return out;
}

uint32_t muted(uint32_t foreground, uint32_t background)
{
    return mixed(foreground, background, 22);
}

void paint_item(::Display* display, ::Window window, const Style& style,
                uint8_t state, int width, int height, XftFont* font,
                const std::string& text, const ItemIcon& icon, int padding,
                bool center)
{
    const uint32_t fg = style.get_fg(state);
    const uint32_t bg = style.get_bg(state);
    // the background is for what the server shows by itself; the content is
    // drawn off the screen and copied, so a widget that changes does not blink
    XSetWindowBackground(display, window, bg);
    const int screen = XDefaultScreen(display);
    Visual* const visual = XDefaultVisual(display, screen);
    const Pixmap picture = XCreatePixmap(
            display, window, tiny::x_dim(width), tiny::x_dim(height),
            static_cast<unsigned>(XDefaultDepth(display, screen)));
    GC gc = XCreateGC(display, picture, 0, nullptr);
    XSetForeground(display, gc, bg);
    XFillRectangle(display, picture, gc, 0, 0, tiny::x_dim(width),
                   tiny::x_dim(height));

    int x = padding;
    if (icon.room) {
        const int size = ItemIcon::size_for(height);
        const XRenderPictFormat* format =
                XRenderFindVisualFormat(display, visual);
        if (icon.icons != nullptr && format != nullptr) {
            const Picture target =
                    XRenderCreatePicture(display, picture, format, 0, nullptr);
            if (!icon.under.empty()) {
                icon.icons->compose(target, icon.under, size, dimmed(fg, bg),
                                    size, height, x, 0);
            }
            if (!icon.name.empty()) {
                icon.icons->compose(target, icon.name, size, fg, size, height,
                                    x, 0);
            }
            XRenderFreePicture(display, target);
        }
        x += icon.width_for(height);
    }
    const Ink ink(display, fg);
    XftDraw* draw = XftDrawCreate(display, picture, visual,
                                  XDefaultColormap(display, screen));
    if (center && !icon.room) {
        x = std::max(padding, (width - extent(display, font, text)) / 2);
    }
    text_at(draw, ink, font, x, 0, height, text);
    XftDrawDestroy(draw);
    XCopyArea(display, picture, window, gc, 0, 0, tiny::x_dim(width),
              tiny::x_dim(height), 0, 0);
    XFreeGC(display, gc);
    XFreePixmap(display, picture);
}

PluginLabel::PluginLabel(const std::string& initial, const std::string& sample,
                         ItemIcon icon):
    tiny::Label(1, wm::shell_theme.panel, initial), item(std::move(icon))
{
    name = "plugin_label";
    resize(panel_text_width(display, get_padding(),
                            font.get(display, get_style().get_font()), initial,
                            sample) +
                   item.width_for(wm::shell_theme.panel),
           wm::shell_theme.panel);
}

PluginLabel::~PluginLabel() = default;

void PluginLabel::set_icon(const std::string& icon, const std::string& under)
{
    if (item.name == icon && item.under == under) {
        return;
    }
    item.name = icon;
    item.under = under;
    if (is_maped) {
        on_expose(XEvent(), nullptr);
    }
}

void PluginLabel::on_expose(const XEvent&, void*)
{
    paint_item(display, window, get_style(), get_theme_state(), width, height,
               font.get(display, get_style().get_font()), get_text(), item,
               get_padding(), false);
}

PluginButton::PluginButton(const std::string& initial,
                           const std::string& sample, ItemIcon icon):
    tiny::LabelButton(1, wm::shell_theme.panel, initial), item(std::move(icon))
{
    name = "plugin_button";
    set_border(0);
    resize(panel_text_width(display, get_padding(),
                            font.get(display, get_style().get_font()), initial,
                            sample) +
                   item.width_for(wm::shell_theme.panel),
           wm::shell_theme.panel);
}

PluginButton::~PluginButton()
{
    if (event_done) {
        disconnect(ButtonPress);
    }
}

void PluginButton::set_events(long mask)
{
    tiny::LabelButton::set_events(ButtonPressMask | mask);
    connect(ButtonPress, [this](const XEvent& e) {
        const int step = wheel_step(e.xbutton.button);
        if (step != 0 && on_wheel) {
            on_wheel(step);
        }
    });
}

void PluginButton::on_button_release(const XEvent& e, void* data)
{
    if (e.xbutton.button < Button4) {
        tiny::LabelButton::on_button_release(e, data);
    }
}

int wheel_step(unsigned int button)
{
    if (button == Button4) {
        return 1;
    }
    return button == Button5 ? -1 : 0;
}

void PluginButton::set_icon(const std::string& icon, const std::string& under)
{
    if (item.name == icon && item.under == under) {
        return;
    }
    item.name = icon;
    item.under = under;
    if (is_maped) {
        on_expose(XEvent(), nullptr);
    }
}

void PluginButton::on_expose(const XEvent&, void*)
{
    paint_item(display, window, get_style(), get_theme_state(), width, height,
               font.get(display, get_style().get_font()), get_text(), item,
               get_padding(), true);
}

// ---- the window of a plugin ----

PopupLayout
popup_layout(const PopupContent& content, int line, int icon_size, int big_line,
             int limit,
             const std::function<int(const std::string&)>& text_width,
             const std::function<int(const std::string&)>& big_width)
{
    const int pad = std::max(10, line * 4 / 5);
    const int gap = pad / 2;
    PopupLayout out;
    out.field_width = text_width("mmmmmmmmmmmmmmmm");
    int wide = 240;

    const bool has_header = !content.icon.empty() || !content.title.empty() ||
                            !content.subtitle.empty() || !content.value.empty();
    if (has_header) {
        const int icon = content.icon.empty() ? 0 : 2 * icon_size;
        out.header_height = std::max(
                {icon, 2 * line + 2, content.value.empty() ? 0 : big_line});
        int need = 2 * pad + std::max(text_width(content.title),
                                      text_width(content.subtitle));
        need += icon != 0 ? icon + pad : 0;
        if (!content.value.empty()) {
            int widest = big_width(content.value);
            for (const std::string& sample : content.value_samples) {
                widest = std::max(widest, big_width(sample));
            }
            need += widest + pad;
        }
        wide = std::max(wide, need);
    }
    const FaderSizes sizes =
            fader_sizes(line, icon_size, text_width("mmmmmmm"));
    // the width first: the faders are placed in it
    for (const PopupSection& section : content.sections) {
        if (!section.heading.empty()) {
            wide = std::max(wide, 2 * pad + text_width(section.heading));
        }
        if (!section.faders.empty()) {
            const auto count = std::min(static_cast<int>(section.faders.size()),
                                        fader_columns);
            int line_wide = count * sizes.column;
            for (int i = 1; i < count; ++i) {
                if (section.faders[static_cast<size_t>(i)].divider) {
                    line_wide += sizes.divider;
                }
            }
            wide = std::max(wide, 2 * pad + line_wide);
        }
        const bool icons =
                std::any_of(section.rows.begin(), section.rows.end(),
                            [](const PopupRow& r) { return !r.icon.empty(); });
        for (const PopupRow& row : section.rows) {
            const int badge = row.badge.empty() ? 0 : icon_size + gap;
            const int value =
                    row.entry ? out.field_width : text_width(row.value) + badge;
            wide = std::max(wide, 2 * pad + (icons ? icon_size + gap : 0) +
                                          text_width(row.label) + 2 * pad +
                                          value);
        }
    }
    out.width = std::min(wide, std::max(limit, 1));

    int y = pad;
    if (has_header) {
        y += out.header_height + pad;
    }
    for (const PopupSection& section : content.sections) {
        PopupLayout::Line heading;
        if (!section.heading.empty()) {
            heading.y = y;
            heading.height = line + gap;
            y += heading.height;
        }
        out.headings.push_back(heading);
        int faders_high = 0;
        out.faders.push_back(place_faders(section.faders, sizes, pad,
                                          out.width - 2 * pad, y,
                                          &faders_high));
        y += faders_high;
        std::vector<PopupLayout::Line> rows;
        for (size_t i = 0; i < section.rows.size(); ++i) {
            PopupLayout::Line one;
            one.y = y;
            one.height = std::max(line, icon_size) + gap;
            y += one.height;
            rows.push_back(one);
        }
        out.rows.push_back(std::move(rows));
        y += gap;
    }
    out.height = std::max(y, 2 * pad);
    return out;
}

std::vector<RowRef> popup_targets(const PopupContent& content)
{
    std::vector<RowRef> found;
    for (size_t s = 0; s < content.sections.size(); ++s) {
        const auto section = static_cast<int>(s);
        const auto& faders = content.sections[s].faders;
        for (size_t f = 0; f < faders.size(); ++f) {
            const PopupFader& fader = faders[f];
            const auto index = static_cast<int>(f);
            if (fader.dim) {
                continue;
            }
            if (fader.on_label >= 0) {
                found.push_back({section, index, FaderPart::Label});
            }
            if (fader.on_level >= 0) {
                found.push_back({section, index, FaderPart::Level});
            }
            if (fader.balance && fader.on_balance >= 0) {
                found.push_back({section, index, FaderPart::Balance});
            }
            if (fader.on_mute >= 0) {
                found.push_back({section, index, FaderPart::Mute});
            }
        }
        const auto& rows = content.sections[s].rows;
        for (size_t r = 0; r < rows.size(); ++r) {
            if (rows[r].target()) {
                found.push_back({section, static_cast<int>(r)});
            }
        }
    }
    return found;
}

RowRef popup_row_at(const PopupLayout& layout, const PopupContent& content,
                    int y)
{
    for (const RowRef& row : popup_targets(content)) {
        const auto s = static_cast<size_t>(row.section);
        const auto r = static_cast<size_t>(row.row);
        if (row.part != FaderPart::Row || s >= layout.rows.size() ||
            r >= layout.rows[s].size()) {
            continue;
        }
        const PopupLayout::Line& line = layout.rows[s][r];
        if (y >= line.y && y < line.y + line.height) {
            return row;
        }
    }
    return {};
}

RowRef popup_fader_at(const PopupLayout& layout, const PopupContent& content,
                      int x, int y)
{
    for (const RowRef& row : popup_targets(content)) {
        const auto s = static_cast<size_t>(row.section);
        const auto f = static_cast<size_t>(row.row);
        if (row.part == FaderPart::Row || s >= layout.faders.size() ||
            f >= layout.faders[s].size()) {
            continue;
        }
        const Rect& at = layout.faders[s][f].part(row.part);
        if (x >= at.x && x < at.x + at.width && y >= at.y &&
            y < at.y + at.height) {
            return row;
        }
    }
    return {};
}

std::vector<std::string>
wrap_text(const std::string& text, int width,
          const std::function<int(const std::string&)>& text_width)
{
    std::vector<std::string> lines;
    std::string line;
    size_t from = 0;
    while (from < text.size()) {
        const size_t space = std::min(text.find(' ', from), text.size());
        const std::string word = text.substr(from, space - from);
        from = space + 1;
        if (word.empty()) {
            continue;
        }
        std::string longer = line;
        longer += line.empty() ? "" : " ";
        longer += word;
        if (!line.empty() && text_width(longer) > width) {
            lines.push_back(line);
            longer = word;
        }
        line = longer;
    }
    if (!line.empty()) {
        lines.push_back(line);
    }
    return lines;
}

int clamp_scroll(int scroll, int content_height, int view_height)
{
    return std::max(0, std::min(scroll, content_height - view_height));
}

int scroll_to_show(int scroll, int top, int bottom, int view_height)
{
    if (top < scroll || bottom - top >= view_height) {
        return top;
    }
    if (bottom > scroll + view_height) {
        return bottom - view_height;
    }
    return scroll;
}

namespace {

//! The number of characters (not bytes) of a UTF-8 text
size_t characters(const std::string& text)
{
    return static_cast<size_t>(
            std::count_if(text.begin(), text.end(), [](char c) {
                return (static_cast<unsigned char>(c) & 0xC0U) != 0x80U;
            }));
}

//! The longest text that a field takes, in bytes
constexpr size_t field_limit = 256;

//! A step of a key or of the wheel on the sliders of a level and of a balance
constexpr double level_step = 0.05;
constexpr double balance_step = 0.1;

} // namespace

PluginPopup::PluginPopup(wm::SymbolicIcons* icons_arg):
    tiny::Popover(1, 1), icons(icons_arg)
{
    name = "plugin_popup";
    set_style_override(&wm::shell_theme.panel_widgets);
    field.reserve(field_limit);
}

PluginPopup::~PluginPopup()
{
    if (event_done) {
        disconnect(Expose);
        disconnect(KeyPress);
        disconnect(ButtonPress);
        disconnect(ButtonRelease);
        disconnect(MotionNotify);
        disconnect(LeaveNotify);
    }
    field.wipe();
    close_font();
}

void PluginPopup::close_font()
{
    // the font of a display that is closed is closed with it
    if (big_font != nullptr && Display::live_serial() == big_font_serial) {
        XftFontClose(display, big_font);
    }
    big_font = nullptr;
}

void PluginPopup::realize(::Window root, int x, int y)
{
    tiny::Popover::realize(root, x, y);
    // what is shown stays while the size changes, until it is painted again
    XSetWindowAttributes keep;
    keep.bit_gravity = NorthWestGravity;
    XChangeWindowAttributes(display, window, CWBitGravity, &keep);
    input = std::make_unique<InputMethod>(display, window);
}

void PluginPopup::set_events(long mask)
{
    tiny::Popover::set_events(mask | ExposureMask | KeyPressMask |
                              ButtonPressMask | ButtonReleaseMask |
                              PointerMotionMask | LeaveWindowMask);
    connect(Expose, [this](const XEvent& e) { on_expose(e, nullptr); });
    connect(KeyPress, [this](const XEvent& e) { on_key(e); });
    connect(ButtonPress, [this](const XEvent& e) { on_press(e); });
    connect(ButtonRelease, [this](const XEvent& e) { on_release(e); });
    connect(MotionNotify, [this](const XEvent& e) { on_motion(e); });
    connect(LeaveNotify, [this](const XEvent&) { set_hint({}); });
}

void PluginPopup::unmap()
{
    field.wipe(); // a password is not kept for the next time
    field_key.clear();
    dragged = {};
    hint = {};
    opener.clear();
    tiny::Popover::unmap();
}

const PopupFader* PluginPopup::fader_of(RowRef row) const
{
    if (!row.valid() || row.part == FaderPart::Row ||
        static_cast<size_t>(row.section) >= shown.sections.size()) {
        return nullptr;
    }
    const auto& faders =
            shown.sections[static_cast<size_t>(row.section)].faders;
    return static_cast<size_t>(row.row) < faders.size()
                   ? &faders[static_cast<size_t>(row.row)]
                   : nullptr;
}

std::string PluginPopup::name_of(RowRef row) const
{
    std::string own;
    if (const PopupFader* fader = fader_of(row)) {
        own = "f" + std::to_string(static_cast<int>(row.part)) + fader->key();
    } else if (const PopupRow* one = row_of(row)) {
        own = "r" + one->key();
    } else {
        return "";
    }
    return shown.sections[static_cast<size_t>(row.section)].heading + '\n' +
           own;
}

std::string PluginPopup::key_of(RowRef row) const
{
    const std::string wanted = name_of(row);
    if (wanted.empty()) {
        return "";
    }
    // two of the same name: which of them it is
    int before = 0;
    for (const RowRef& other : popup_targets(shown)) {
        if (other == row) {
            break;
        }
        before += name_of(other) == wanted ? 1 : 0;
    }
    return std::to_string(before) + '\n' + wanted;
}

RowRef PluginPopup::find_key(const std::string& key) const
{
    if (!key.empty()) {
        for (const RowRef& row : popup_targets(shown)) {
            if (key_of(row) == key) {
                return row;
            }
        }
    }
    return {};
}

RowRef PluginPopup::find_name(const std::string& wanted) const
{
    for (size_t s = 0; !wanted.empty() && s < shown.sections.size(); ++s) {
        for (size_t f = 0; f < shown.sections[s].faders.size(); ++f) {
            const RowRef row{static_cast<int>(s), static_cast<int>(f),
                             FaderPart::Label};
            if (name_of(row) == wanted) {
                return row;
            }
        }
    }
    return {};
}

bool PluginPopup::has_target(RowRef row) const
{
    const std::vector<RowRef> targets = popup_targets(shown);
    return std::find(targets.begin(), targets.end(), row) != targets.end();
}

PopupLayout::Line PluginPopup::line_of(RowRef row) const
{
    const auto s = static_cast<size_t>(row.section);
    const auto r = static_cast<size_t>(row.row);
    if (row.part == FaderPart::Row) {
        return layout.rows[s][r];
    }
    const Rect& at = layout.faders[s][r].part(row.part);
    return {at.y, at.height};
}

const PopupRow* PluginPopup::row_of(RowRef row) const
{
    if (!row.valid() || row.part != FaderPart::Row ||
        static_cast<size_t>(row.section) >= shown.sections.size()) {
        return nullptr;
    }
    const auto& rows = shown.sections[static_cast<size_t>(row.section)].rows;
    return static_cast<size_t>(row.row) < rows.size()
                   ? &rows[static_cast<size_t>(row.row)]
                   : nullptr;
}

void PluginPopup::open(const PopupContent& content, ::Window anchor,
                       ::Window bounds)
{
    opened_under = anchor;
    XftFont* font = get_style().get_font();
    close_font(); // the font of the style may have changed since the last time
    big_font = scaled_font(display, font, 2.2);
    big_font_serial = Display::live_serial();
    XftFont* big = big_font != nullptr ? big_font : font;

    XWindowAttributes at;
    XWindowAttributes inside;
    XWindowAttributes screen;
    int ax = 0;
    int ay = 0;
    int bx = 0;
    int by = 0;
    ::Window ignored = None;
    if (XGetWindowAttributes(display, anchor, &at) == 0 ||
        XGetWindowAttributes(display, bounds, &inside) == 0 ||
        XGetWindowAttributes(display, parent, &screen) == 0 ||
        XTranslateCoordinates(display, anchor, parent, 0, 0, &ax, &ay,
                              &ignored) == 0 ||
        XTranslateCoordinates(display, bounds, parent, 0, 0, &bx, &by,
                              &ignored) == 0) {
        return;
    }

    // What stays when a window that is open is shown again (an answer that
    // came late): the lit row, the text typed in the field and the place
    const bool again = is_maped;
    std::string lit;
    std::string held;
    std::string tip;
    double held_value = 0;
    int held_x = 0; // where on the screen the slider that is held was
    int held_y = 0;
    XWindowAttributes before_move{};
    if (again) {
        lit = key_of(selected);
        if (tipped(hint) != nullptr) {
            tip = name_of(hint);
        }
        if (const PopupFader* fader = fader_of(dragged)) {
            held = key_of(dragged);
            held_value = dragged.part == FaderPart::Balance
                                 ? fader->balance.value_or(0)
                                 : fader->level;
            const Rect& was =
                    layout.faders[static_cast<size_t>(dragged.section)]
                                 [static_cast<size_t>(dragged.row)]
                                         .part(dragged.part);
            XGetWindowAttributes(display, window, &before_move);
            held_x = before_move.x + was.x;
            held_y = was.y - scroll;
        }
    } else {
        field.wipe();
        field_key.clear();
        scroll = 0;
    }
    shown = content;
    // the tooltip stays with its fader, wherever it is now
    hint = find_name(tip);
    selected = {};
    std::string entry_key;
    for (const RowRef& row : popup_targets(shown)) {
        const PopupRow* const one = row_of(row);
        if (one != nullptr && one->entry && entry_key.empty()) {
            entry_key = one->key();
            selected = row; // the user goes to type
        }
    }
    // a field that was not there before gets the keys, whatever was lit
    const bool new_field = !entry_key.empty() && entry_key != field_key;
    if (entry_key != field_key) {
        field.wipe();
        field_key = entry_key;
    }
    if (!new_field) {
        RowRef before = find_key(lit);
        if (!before.valid() && !lit.empty()) {
            before = find_key(opener);
        }
        if (before.valid()) {
            selected = before;
        }
    }
    // a slider that the pointer holds stays where the pointer put it
    dragged = find_key(held);
    if (fader_of(dragged) != nullptr) {
        PopupFader& fader = shown.sections[static_cast<size_t>(dragged.section)]
                                    .faders[static_cast<size_t>(dragged.row)];
        if (dragged.part == FaderPart::Balance) {
            fader.balance = held_value;
        } else {
            fader.level = held_value;
        }
    }

    line_height = font->ascent + font->descent;
    layout = popup_layout(
            shown, line_height, ItemIcon::size_for(wm::shell_theme.panel),
            big->ascent + big->descent, inside.width - 2 * get_border(),
            [&](const std::string& s) { return extent(display, font, s); },
            [&](const std::string& s) { return extent(display, big, s); });
    // a window that does not fit under the widget is scrolled
    const int pad = std::max(10, line_height * 4 / 5);
    const int room = screen.height - (ay + at.height) - 2 * get_border() - pad;
    view_height = std::min(layout.height, std::max(room, 4 * line_height));
    scroll = clamp_scroll(scroll, layout.height, view_height);
    // the server must not clear a window that is open when its size changes: it
    // would blink before it is painted
    if (again) {
        XSetWindowBackgroundPixmap(display, window, None);
    } else {
        XSetWindowBackground(display, window,
                             get_style().get_bg(get_theme_state()));
    }
    resize(layout.width, view_height);
    // the server tells the size later, popup() needs it now
    width = layout.width;
    height = view_height;
    if (!again) {
        reveal_selected();
    }
    // under the widget, but inside of the panel
    int left = ax + at.width / 2 - layout.width / 2;
    left = std::max(bx, std::min(left, bx + inside.width - layout.width -
                                               2 * get_border()));
    if (fader_of(dragged) != nullptr) {
        const Rect& now = layout.faders[static_cast<size_t>(dragged.section)]
                                       [static_cast<size_t>(dragged.row)]
                                               .part(dragged.part);
        drag_shift_x += left + now.x - held_x;
        drag_shift_y += now.y - scroll - held_y;
    }
    if (again) { // popup() would raise it and take the focus again
        XMoveWindow(display, window, left, ay + at.height);
    } else {
        popup(left + layout.width / 2, ay + at.height);
    }
    paint();
}

std::string PluginPopup::field_text(size_t* cursor) const
{
    const std::string& text = field.text();
    const bool secret = std::any_of(
            shown.sections.begin(), shown.sections.end(),
            [](const PopupSection& section) {
                return std::any_of(
                        section.rows.begin(), section.rows.end(),
                        [](const PopupRow& r) { return r.entry && r.secret; });
            });
    if (!secret) {
        *cursor = field.cursor();
        return text;
    }
    std::string dots;
    for (size_t i = 0; i < characters(text); ++i) {
        dots += "•";
    }
    *cursor = characters(text.substr(0, field.cursor())) * 3;
    return dots;
}

void PluginPopup::on_expose(const XEvent&, void*)
{
    paint();
}

void PluginPopup::paint()
{
    if (!is_maped) {
        return;
    }
    const uint8_t state = get_theme_state();
    const Style& style = get_style();
    const uint32_t fg = style.get_fg(state);
    const uint32_t bg = style.get_bg(state);
    const uint32_t soft = dimmed(fg, bg);
    XftFont* font = style.get_font();
    XftFont* big = big_font != nullptr ? big_font : font;
    const int line = font->ascent + font->descent;
    const int icon_size = ItemIcon::size_for(wm::shell_theme.panel);
    const int pad = std::max(10, line * 4 / 5);
    const int gap = pad / 2;
    const int right = layout.width - pad;
    const int off = -scroll; // the content is moved up by what is scrolled

    // drawn off the screen and copied, so a slider that is dragged does not
    // flicker
    const int screen = XDefaultScreen(display);
    Visual* const visual = XDefaultVisual(display, screen);
    const auto depth = static_cast<unsigned>(XDefaultDepth(display, screen));
    const Pixmap picture =
            XCreatePixmap(display, window, tiny::x_dim(layout.width),
                          tiny::x_dim(view_height), depth);
    GC gc = XCreateGC(display, picture, 0, nullptr);
    XSetForeground(display, gc, bg);
    XFillRectangle(display, picture, gc, 0, 0, tiny::x_dim(layout.width),
                   tiny::x_dim(view_height));
    const XRenderPictFormat* format = XRenderFindVisualFormat(display, visual);
    const Picture target = format == nullptr
                                   ? None
                                   : XRenderCreatePicture(display, picture,
                                                          format, 0, nullptr);
    const auto draw_icon = [&](const std::string& icon, int size,
                               uint32_t color, int box_width, int box_height,
                               int x, int y) {
        if (icons != nullptr && target != None && !icon.empty()) {
            icons->compose(target, icon, size, color, box_width, box_height, x,
                           y);
        }
    };
    XftDraw* draw = XftDrawCreate(display, picture, visual,
                                  XDefaultColormap(display, screen));
    const Ink ink(display, fg);
    const Ink faint(display, muted(fg, bg));
    const Ink lit(display, mixed(bg, fg, 16));

    if (layout.header_height > 0) {
        int x = pad;
        const int top = pad + off;
        if (!shown.icon.empty() && icons != nullptr) {
            const int size = 2 * icon_size;
            draw_icon(shown.icon, size, fg, size, layout.header_height, x, top);
            x += size + pad;
        }
        const int lines = shown.subtitle.empty() ? 1 : 2;
        const int block = lines * line + (lines - 1) * 2;
        const int first = top + (layout.header_height - block) / 2;
        text_at(draw, ink, font, x, first, line, shown.title);
        text_at(draw, faint, font, x, first + line + 2, line, shown.subtitle);
        if (!shown.value.empty()) {
            const int w = extent(display, big, shown.value);
            text_at(draw, ink, big, right - w, top, layout.header_height,
                    shown.value);
        }
    }
    for (size_t i = 0; i < shown.sections.size(); ++i) {
        const PopupSection& section = shown.sections[i];
        if (!section.heading.empty()) {
            text_at(draw, faint, font, pad, layout.headings[i].y + off,
                    layout.headings[i].height - gap / 2, section.heading);
        }
        const FaderPaint with{display, picture, target, draw,
                              font,    icons,   fg,     bg};
        for (size_t f = 0; f < section.faders.size(); ++f) {
            const bool on = selected.section == static_cast<int>(i) &&
                            selected.row == static_cast<int>(f) &&
                            selected.part != FaderPart::Row;
            paint_fader(with, section.faders[f], layout.faders[i][f], off,
                        on ? selected.part : FaderPart::Row);
        }
        const bool icons_here =
                std::any_of(section.rows.begin(), section.rows.end(),
                            [](const PopupRow& r) { return !r.icon.empty(); });
        for (size_t r = 0; r < section.rows.size(); ++r) {
            const PopupRow& row = section.rows[r];
            const PopupLayout::Line& at = layout.rows[i][r];
            const int top = at.y + off;
            if (top + at.height < 0 || top > view_height) {
                continue; // scrolled away
            }
            const bool on = selected ==
                            RowRef{static_cast<int>(i), static_cast<int>(r)};
            if (on || row.marked) {
                fill_rect(draw, lit.color, 0, top, layout.width, at.height);
            }
            if (row.marked) {
                fill_rect(draw, ink.color, 2, top + 2, 3, at.height - 4);
            }
            const Ink& main = row.dim ? faint : ink;
            int x = pad;
            if (icons_here) {
                draw_icon(row.icon, icon_size, row.dim ? soft : fg, icon_size,
                          at.height, x, top);
                x += icon_size + gap;
            }
            text_at(draw, main, font, x, top, at.height, row.label);
            if (row.entry) {
                size_t cursor = 0;
                const std::string typed = field_text(&cursor);
                paint_field(display, draw, ink, faint, font, layout.field_width,
                            right, top, at.height, on, typed, cursor);
                continue;
            }
            const int w = extent(display, font, row.value);
            text_at(draw, faint, font, right - w, top, at.height, row.value);
            draw_icon(row.badge, icon_size, soft, icon_size, at.height,
                      right - w - gap - icon_size, top);
        }
    }
    if (layout.height > view_height) { // where the window is in the content
        const int bar =
                std::max(2 * pad, view_height * view_height / layout.height);
        const int at = (view_height - bar) * scroll /
                       std::max(1, layout.height - view_height);
        fill_rect(draw, faint.color, layout.width - 3, at, 3, bar);
    }
    paint_hint(draw, font, fg, bg); // over everything
    XftDrawDestroy(draw);
    if (target != None) {
        XRenderFreePicture(display, target);
    }
    XCopyArea(display, picture, window, gc, 0, 0, tiny::x_dim(layout.width),
              tiny::x_dim(view_height), 0, 0);
    XFreeGC(display, gc);
    XFreePixmap(display, picture);
}

void PluginPopup::select(RowRef row)
{
    if (row == selected) {
        return;
    }
    selected = row;
    paint();
}

void PluginPopup::set_fader(RowRef row, double value)
{
    if (fader_of(row) == nullptr || row.part == FaderPart::Mute) {
        return;
    }
    PopupFader& fader = shown.sections[static_cast<size_t>(row.section)]
                                .faders[static_cast<size_t>(row.row)];
    const bool balance = row.part == FaderPart::Balance;
    const double before = balance ? fader.balance.value_or(0) : fader.level;
    if (std::fabs(value - before) < 0.001) {
        return;
    }
    if (balance) {
        fader.balance = value;
    } else {
        fader.level = value;
    }
    // the number is copied: the plugin may show the window again from the
    // function, which replaces the faders
    const int number = balance ? fader.on_balance : fader.on_level;
    paint();
    if (fader_action) {
        fader_action(number, row.part, value);
    }
}

void PluginPopup::nudge_fader(RowRef row, int steps)
{
    const PopupFader* const fader = fader_of(row);
    if (fader == nullptr) {
        return;
    }
    const bool balance = row.part == FaderPart::Balance;
    const double step = balance ? balance_step : level_step;
    double value = (balance ? fader->balance.value_or(0) : fader->level) +
                   steps * step;
    value = std::round(value * 100) / 100;
    // a level that something else set over 100 % does not fall by a step up
    if (!balance && steps > 0 && fader->level > 1) {
        return;
    }
    value = std::max(balance ? -1.0 : 0.0, std::min(value, 1.0));
    set_fader(row, value);
}

void PluginPopup::click_name(RowRef row)
{
    const PopupFader* const fader = fader_of(row);
    if (fader == nullptr || fader->on_label < 0) {
        return;
    }
    const int number = fader->on_label; // the faders may be replaced
    opener = key_of(row);
    paint();
    if (fader_action) {
        fader_action(number, FaderPart::Label, 0);
    }
}

const PopupFader* PluginPopup::tipped(RowRef row) const
{
    const PopupFader* const fader = fader_of(row);
    return fader != nullptr && !fader->tooltip.empty() ? fader : nullptr;
}

std::string PluginPopup::hinted() const
{
    const PopupFader* const fader = tipped(hint);
    return fader != nullptr ? fader->key() : "";
}

void PluginPopup::set_hint(RowRef row)
{
    if (tipped(row) == nullptr) {
        row = {};
    }
    if (hint != row) {
        hint = row;
        paint();
    }
}

RowRef PluginPopup::hint_at(int x, int y) const
{
    for (size_t s = 0; s < layout.faders.size(); ++s) {
        for (size_t f = 0; f < layout.faders[s].size(); ++f) {
            const Rect& at = layout.faders[s][f].label;
            if (x >= at.x && x < at.x + at.width && y >= at.y &&
                y < at.y + at.height) {
                return {static_cast<int>(s), static_cast<int>(f),
                        FaderPart::Label};
            }
        }
    }
    return {};
}

void PluginPopup::paint_hint(XftDraw* draw, XftFont* font, uint32_t fg,
                             uint32_t bg) const
{
    const PopupFader* const fader = tipped(hint);
    if (fader == nullptr || dragged.valid()) {
        return;
    }
    const int line = font->ascent + font->descent;
    const int inset = std::max(4, line / 3);
    const int room = layout.width - 4 * inset;
    const std::vector<std::string> lines =
            wrap_text(fader->tooltip, room, [&](const std::string& word) {
                return extent(display, font, word);
            });
    int wide = 0;
    for (const std::string& one : lines) {
        wide = std::max(wide, extent(display, font, one));
    }
    wide = std::min(wide, room) + 2 * inset;
    const int high = static_cast<int>(lines.size()) * line + 2 * inset;
    const Rect& label = layout.faders[static_cast<size_t>(hint.section)]
                                     [static_cast<size_t>(hint.row)]
                                             .label;
    const int left =
            std::max(inset, std::min(label.x + label.width / 2 - wide / 2,
                                     layout.width - inset - wide));
    // over the name, so the slider stays free; under it without room
    int top = label.y - scroll - high - 2;
    if (top < 0) {
        top = label.y - scroll + label.height + 2;
    }
    const Ink box(display, fg);
    const Ink letters(display, bg);
    fill_rect(draw, box.color, left, top, wide, high);
    for (size_t i = 0; i < lines.size(); ++i) {
        text_at(draw, letters, font, left + inset,
                top + inset + static_cast<int>(i) * line, line,
                tiny::fit_text(display, font, lines[i], room));
    }
}

void PluginPopup::toggle_mute(RowRef row)
{
    row.part = FaderPart::Mute;
    if (!has_target(row)) {
        return;
    }
    PopupFader& fader = shown.sections[static_cast<size_t>(row.section)]
                                .faders[static_cast<size_t>(row.row)];
    fader.muted = !fader.muted;
    const int number = fader.on_mute;
    const bool now = fader.muted;
    paint();
    if (fader_action) {
        fader_action(number, FaderPart::Mute, now ? 1 : 0);
    }
}

void PluginPopup::drag_to(int x, int y)
{
    if (fader_of(dragged) == nullptr) {
        return;
    }
    const Rect& at = layout.faders[static_cast<size_t>(dragged.section)]
                                  [static_cast<size_t>(dragged.row)]
                                          .part(dragged.part);
    if (dragged.part == FaderPart::Balance) {
        set_fader(dragged, balance_at(at, line_height, x + drag_shift_x));
    } else {
        set_fader(dragged, level_at(at, std::max(4, line_height / 3),
                                    y + drag_shift_y + scroll));
    }
}

void PluginPopup::reveal_selected()
{
    if (!selected.valid()) {
        return;
    }
    const PopupLayout::Line at = line_of(selected);
    const std::vector<RowRef> targets = popup_targets(shown);
    // the first and the last of them show what is before and after them
    int top = selected == targets.front() ? 0 : at.y;
    const int bottom =
            selected == targets.back() ? layout.height : at.y + at.height;
    if (top > 0 && selected.part != FaderPart::Row) {
        // with the name of the fader, and the heading over the first line of
        // them, when it all fits
        const auto s = static_cast<size_t>(selected.section);
        const auto& places = layout.faders[s];
        const int column = places[static_cast<size_t>(selected.row)].column.y;
        const PopupLayout::Line& heading = layout.headings[s];
        const int over = heading.height > 0 && column == places.front().column.y
                                 ? heading.y
                                 : column;
        top = bottom - over <= view_height ? over : top;
    }
    scroll = clamp_scroll(scroll_to_show(scroll, top, bottom, view_height),
                          layout.height, view_height);
}

void PluginPopup::move_selection(int step)
{
    const std::vector<RowRef> targets = popup_targets(shown);
    if (targets.empty()) {
        return;
    }
    const auto count = static_cast<int>(targets.size());
    const auto found = std::find(targets.begin(), targets.end(), selected);
    int index = step > 0 ? 0 : count - 1;
    if (found != targets.end()) {
        index = std::max(
                0, std::min(count - 1,
                            static_cast<int>(found - targets.begin()) + step));
    }
    selected = targets[static_cast<size_t>(index)];
    reveal_selected();
    paint();
}

void PluginPopup::scroll_by(int delta)
{
    const int now = scroll;
    scroll = clamp_scroll(scroll + delta, layout.height, view_height);
    if (scroll != now) {
        hint = {}; // the content moved under the pointer
        paint();
    }
}

void PluginPopup::activate(RowRef row)
{
    const PopupRow* const one = row_of(row);
    if (one == nullptr || !one->target()) {
        return;
    }
    // what is needed is copied: the plugin may show the window again from the
    // action, which replaces the rows
    const int number = one->action;
    if (number < 0) { // a field without a function keeps what was typed
        return;
    }
    std::string text;
    if (one->entry) {
        text = field.text();
        field.wipe();
    }
    if (action) {
        action(number, text);
    }
    std::fill(text.begin(), text.end(), '\0'); // not left in memory
}

void PluginPopup::on_wheel_outside(const XButtonEvent& e)
{
    const int step = wheel_step(e.button);
    if (step == 0 || !on_anchor_wheel) {
        return;
    }
    XWindowAttributes at;
    int x = 0;
    int y = 0;
    ::Window ignored = None;
    if (XGetWindowAttributes(display, opened_under, &at) != 0 &&
        XTranslateCoordinates(display, e.root, opened_under, e.x_root, e.y_root,
                              &x, &y, &ignored) != 0 &&
        x >= 0 && y >= 0 && x < at.width && y < at.height) {
        on_anchor_wheel(step);
    }
}

void PluginPopup::on_press(const XEvent& e)
{
    const int x = e.xbutton.x;
    const int y = e.xbutton.y + scroll;
    const int step = wheel_step(e.xbutton.button);
    if (step != 0) {
        // over a slider the wheel moves it, elsewhere it scrolls
        RowRef at = popup_fader_at(layout, shown, x, y);
        if (at.part == FaderPart::Mute || at.part == FaderPart::Label) {
            at.part = FaderPart::Level;
        }
        if (at.valid() && has_target(at)) {
            nudge_fader(at, step);
        } else {
            scroll_by(-step * 3 * line_height);
        }
        return;
    }
    if (e.xbutton.button != Button1) {
        return;
    }
    const RowRef part = popup_fader_at(layout, shown, x, y);
    if (part.valid()) {
        select(part);
        if (part.part == FaderPart::Label) {
            hint = {};
            click_name(part);
        } else if (part.part == FaderPart::Mute) {
            toggle_mute(part);
        } else {
            hint = {};
            dragged = part;
            drag_shift_x = 0;
            drag_shift_y = 0;
            drag_to(x, e.xbutton.y);
        }
        return;
    }
    const RowRef row = popup_row_at(layout, shown, y);
    if (row.valid()) {
        select(row);
        if (!row_of(row)->entry) {
            activate(row);
        }
    }
}

void PluginPopup::on_release(const XEvent& e)
{
    if (e.xbutton.button == Button1) {
        dragged = {};
    }
}

void PluginPopup::on_motion(const XEvent& e)
{
    if (dragged.valid()) {
        // only the last of the motions that wait one after the other matters; what
        // follows a release of the button is not a part of the drag
        XEvent last = e;
        XEvent next;
        while (XEventsQueued(display, QueuedAfterReading) > 0) {
            XPeekEvent(display, &next);
            if (next.type != MotionNotify || next.xmotion.window != window) {
                break;
            }
            XNextEvent(display, &last);
        }
        drag_to(last.xmotion.x, last.xmotion.y);
        return;
    }
    set_hint(hint_at(e.xmotion.x, e.xmotion.y + scroll));
    // a hand that brushes the mouse must not take the keys from the field
    // while a password is typed: only a click or Up and Down leave it
    const PopupRow* const lit = row_of(selected);
    if (lit != nullptr && lit->entry) {
        return;
    }
    const RowRef row = popup_row_at(layout, shown, e.xmotion.y + scroll);
    if (row.valid()) {
        select(row);
    }
}

bool PluginPopup::on_fader_key(KeySym keysym)
{
    if (fader_of(selected) == nullptr) {
        return false;
    }
    const RowRef at = selected;
    const auto with = [&at](FaderPart part) {
        return RowRef{at.section, at.row, part};
    };
    //! The same part of the fader to a side
    const auto beside = [this, &at](int direction) {
        const auto count = static_cast<int>(
                shown.sections[static_cast<size_t>(at.section)].faders.size());
        for (int i = at.row + direction; i >= 0 && i < count; i += direction) {
            const RowRef other{at.section, i, at.part};
            if (has_target(other)) {
                select(other);
                reveal_selected();
                paint();
                return;
            }
        }
    };
    const auto go = [this](RowRef to) {
        select(to);
        reveal_selected();
        paint();
    };
    if (keysym == XK_m || keysym == XK_M) {
        toggle_mute(at);
        return true;
    }
    switch (at.part) {
        case FaderPart::Level:
            if (keysym == XK_Up || keysym == XK_Down) {
                nudge_fader(at, keysym == XK_Up ? 1 : -1);
                return true;
            }
            if (keysym == XK_Left || keysym == XK_Right) {
                beside(keysym == XK_Left ? -1 : 1);
                return true;
            }
            if (keysym == XK_Home || keysym == XK_End) {
                set_fader(at, keysym == XK_Home ? 1 : 0);
                return true;
            }
            break;
        case FaderPart::Balance:
            if (keysym == XK_Left || keysym == XK_Right) {
                nudge_fader(at, keysym == XK_Left ? -1 : 1);
                return true;
            }
            if (keysym == XK_Home) {
                set_fader(at, 0); // the middle
                return true;
            }
            if (keysym == XK_Up && has_target(with(FaderPart::Level))) {
                go(with(FaderPart::Level));
                return true;
            }
            if (keysym == XK_Down && has_target(with(FaderPart::Mute))) {
                go(with(FaderPart::Mute));
                return true;
            }
            break;
        case FaderPart::Mute:
            if (keysym == XK_space || keysym == XK_Return ||
                keysym == XK_KP_Enter) {
                toggle_mute(at);
                return true;
            }
            if (keysym == XK_Left || keysym == XK_Right) {
                beside(keysym == XK_Left ? -1 : 1);
                return true;
            }
            if (keysym == XK_Up) {
                for (const FaderPart part :
                     {FaderPart::Balance, FaderPart::Level}) {
                    if (has_target(with(part))) {
                        go(with(part));
                        return true;
                    }
                }
            }
            if (keysym == XK_Down) { // past the other faders
                for (const RowRef& row : popup_targets(shown)) {
                    if (row.section > at.section ||
                        (row.section == at.section &&
                         row.part == FaderPart::Row)) {
                        go(row);
                        return true;
                    }
                }
                return true;
            }
            break;
        case FaderPart::Label:
            if (keysym == XK_space || keysym == XK_Return ||
                keysym == XK_KP_Enter) {
                click_name(at);
                return true;
            }
            if (keysym == XK_Left || keysym == XK_Right) {
                beside(keysym == XK_Left ? -1 : 1);
                return true;
            }
            if (keysym == XK_Down) {
                for (const FaderPart part :
                     {FaderPart::Level, FaderPart::Balance, FaderPart::Mute}) {
                    if (has_target(with(part))) {
                        go(with(part));
                        return true;
                    }
                }
            }
            break;
        case FaderPart::Row:
            break;
    }
    return false;
}

void PluginPopup::on_key(const XEvent& e)
{
    handle_key(e);
    // the hint follows the keys: it is there while they are on a name
    set_hint(is_maped && selected.part == FaderPart::Label ? selected
                                                           : RowRef{});
}

void PluginPopup::handle_key(const XEvent& e)
{
    KeySym keysym = NoSymbol;
    std::string typed;
    if (input != nullptr) {
        typed = input->lookup(e.xkey, keysym);
    } else {
        keysym = XLookupKeysym(const_cast<XKeyEvent*>(&e.xkey), 0);
    }
    if (on_fader_key(keysym)) {
        return;
    }
    const PopupRow* const row = row_of(selected);
    const bool in_field = row != nullptr && row->entry;
    bool changed = true;
    switch (keysym) {
        case XK_Escape:
            unmap();
            return;
        case XK_Up:
            move_selection(-1);
            return;
        case XK_Down:
        case XK_Tab:
            move_selection(1);
            return;
        case XK_ISO_Left_Tab:
            move_selection(-1);
            return;
        case XK_Return:
        case XK_KP_Enter:
            activate(selected);
            return;
        case XK_Prior:
            scroll_by(-view_height);
            return;
        case XK_Next:
            scroll_by(view_height);
            return;
        case XK_BackSpace:
            changed = in_field && field.backspace();
            break;
        case XK_Delete:
            changed = in_field && field.erase();
            break;
        case XK_Left:
            changed = in_field && field.left();
            break;
        case XK_Right:
            changed = in_field && field.right();
            break;
        case XK_Home:
            changed = in_field && field.home();
            break;
        case XK_End:
            changed = in_field && field.end();
            break;
        default: {
            const bool command = (e.xkey.state & (ControlMask | Mod1Mask)) != 0;
            const bool printable =
                    !typed.empty() && !command &&
                    static_cast<unsigned char>(typed[0]) >= 0x20 &&
                    typed[0] != 0x7F;
            changed = in_field && printable &&
                      field.text().size() + typed.size() <= field_limit &&
                      field.insert(typed);
            break;
        }
    }
    if (changed) {
        paint();
    }
}

} // namespace tiny::plugin
