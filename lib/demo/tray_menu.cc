#include "demo/tray_menu.h"

#include <algorithm>

namespace tiny::demo {

const char* TrayMenu::label(int id)
{
    switch (id) {
        case say_hello:
            return "Say hello";
        case checked:
            return "Checked";
        case remove:
            return "Remove icon";
        default:
            return "";
    }
}

std::vector<uint32_t> tray_picture(int size)
{
    // a color that is seen on light and on dark panels
    constexpr uint32_t orange = 0xffff7800;
    size = std::max(0, size);
    std::vector<uint32_t> rv;
    rv.reserve(static_cast<size_t>(size) * static_cast<size_t>(size));
    // in halves of a pixel, so the middle is a whole number
    const int outer = size * size;
    const int inner = outer / 6;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const int dx = 2 * x + 1 - size;
            const int dy = 2 * y + 1 - size;
            const int far = dx * dx + dy * dy;
            rv.push_back(far <= outer && far >= inner ? orange : 0);
        }
    }
    return rv;
}

} // namespace tiny::demo
