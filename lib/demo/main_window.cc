#include "demo/main_window.h"

#include <X11/keysym.h>

#include "theme.h"

namespace tiny::demo {

namespace {

constexpr int start_width = 420;
constexpr int start_height = 240;

} // namespace

MainWindow::MainWindow(tiny::Display& display_arg): XftWindow(display_arg)
{
    create({"Tiny Demo", "tiny-demo", "TinyDemo", start_width, start_height,
            start_width / 2, start_height / 2, 0, false});
}

void MainWindow::paint()
{
    const auto state = static_cast<uint8_t>(tiny::Style::State::Normal);
    fill(color(tiny::theme.widget.get_bg(state)), {0, 0, width, height});
}

XftColor& MainWindow::color(uint32_t rgb)
{
    XftColor*& found = allocated[rgb];
    if (found == nullptr) {
        found = &alloc_rgb(rgb);
    }
    return *found;
}

void MainWindow::on_key(XKeyEvent& e)
{
    KeySym symbol = NoSymbol;
    lookup(e, symbol);
    if ((e.state & ControlMask) != 0 && (symbol == XK_q || symbol == XK_w)) {
        quit();
    }
}

} // namespace tiny::demo
