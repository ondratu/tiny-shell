#include "demo/main_window.h"

namespace tiny::demo {

namespace {

constexpr int start_width = 420;
constexpr int start_height = 240;

} // namespace

MainWindow::MainWindow(tiny::Display& display_arg): DemoWindow(display_arg)
{
    create({"Tiny Demo", "tiny-demo", "TinyDemo", start_width, start_height,
            start_width / 2, start_height / 2, 0, false});
}

} // namespace tiny::demo
