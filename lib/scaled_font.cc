#include "scaled_font.h"

#include <fontconfig/fontconfig.h>

#include "display.h"

namespace tiny {

XftFont* open_scaled_font(::Display* display, const XftFont* base,
                          double factor)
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

ScaledFont::~ScaledFont()
{
    close();
}

void ScaledFont::close()
{
    // the font of a display that is closed is closed with it
    if (scaled != nullptr && Display::live_serial() == serial) {
        XftFontClose(opened_on, scaled);
    }
    scaled = nullptr;
}

XftFont* ScaledFont::get(::Display* display, XftFont* from)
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
        scaled = open_scaled_font(display, from, factor);
    }
    return scaled != nullptr ? scaled : from;
}

} // namespace tiny
