#include "demo/demo_window.h"

#include <X11/keysym.h>

#include "theme.h"

namespace tiny::demo {

void DemoWindow::paint()
{
    const auto state = static_cast<uint8_t>(tiny::Style::State::Normal);
    const uint32_t rgb = tiny::theme.widget.get_bg(state);
    fill(color(rgb), {0, 0, width, height});
}

XftColor& DemoWindow::color(uint32_t rgb)
{
    XftColor*& found = allocated[rgb];
    if (found == nullptr) {
        found = &alloc_rgb(rgb);
    }
    return *found;
}

void DemoWindow::on_key(XKeyEvent& e)
{
    KeySym symbol = NoSymbol;
    lookup(e, symbol);
    if ((e.state & ControlMask) != 0 && (symbol == XK_q || symbol == XK_w)) {
        quit();
    }
}

} // namespace tiny::demo
