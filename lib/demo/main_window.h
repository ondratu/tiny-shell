#pragma once

#include "demo/demo_window.h"
#include "display.h"

namespace tiny::demo {

//! The window of tiny-demo
class MainWindow : public DemoWindow {
  public:
    explicit MainWindow(tiny::Display& display);

  protected:
    void on_resize(int, int) override {}
};

} // namespace tiny::demo
