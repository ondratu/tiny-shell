#pragma once

#include <cstdint>
#include <map>

#include "display.h"
#include "xft_window.h"

namespace tiny::demo {

//! The window of tiny-demo
class MainWindow : public tiny::XftWindow {
  public:
    explicit MainWindow(tiny::Display& display);

  protected:
    void paint() override;
    void on_resize(int, int) override {}
    void on_key(XKeyEvent& e) override;

  private:
    //! The color of 0xRRGGBB, allocated once
    XftColor& color(uint32_t rgb);

    std::map<uint32_t, XftColor*> allocated;
};

} // namespace tiny::demo
