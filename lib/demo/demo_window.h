#pragma once

#include <cstdint>
#include <map>

#include "display.h"
#include "xft_window.h"

namespace tiny::demo {

//! A window of tiny-demo: it has the background of the theme. Ctrl+Q and
//! Ctrl+W close it.
class DemoWindow : public tiny::XftWindow {
  public:
    //! Take the colors of the theme again
    virtual void restyle() { update(); }

  protected:
    explicit DemoWindow(tiny::Display& display): XftWindow(display) {}

    void paint() override;
    void on_key(XKeyEvent& e) override;

  private:
    //! The color of 0xRRGGBB, allocated once
    XftColor& color(uint32_t rgb);

    std::map<uint32_t, XftColor*> allocated;
};

} // namespace tiny::demo
