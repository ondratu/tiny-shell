#pragma once

#include <cstdint>
#include <map>

#include "display.h"
#include "xft_window.h"

namespace tiny::demo {

//! A window of tiny-demo: it has the background of the theme, the widgets are
//! on it. Ctrl+Q and Ctrl+W close it.
class DemoWindow : public tiny::XftWindow {
  public:
    //! Take the colors of the theme again, also of the widgets
    virtual void restyle() { update(); }

  protected:
    explicit DemoWindow(tiny::Display& display): XftWindow(display) {}

    void paint() override;
    void on_key(XKeyEvent& e) override;

    //! The color of 0xRRGGBB
    XftColor& color(uint32_t rgb);

  private:
    //! The colors by 0xRRGGBB, each allocated once
    std::map<uint32_t, XftColor*> allocated;
};

} // namespace tiny::demo
