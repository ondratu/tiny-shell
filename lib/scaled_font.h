#pragma once

#include <X11/Xft/Xft.h>

namespace tiny {

/**
 * @short Open the font `base` in `factor` times its size.
 *
 * The matched pattern of `base` with another pixel size, so the family and
 * the style stay. Returns nothing when the font has no pixel size or can't be
 * opened; the caller closes the font.
 */
XftFont* open_scaled_font(::Display* display, const XftFont* base,
                          double factor);

/**
 * @short A font `factor` times the size of another one, opened when it is
 * wanted.
 *
 * It is made from the font that `get()` is given, and again when that is
 * another font (a new theme) or the display was opened again.
 */
class ScaledFont {
  public:
    explicit ScaledFont(double factor_arg): factor(factor_arg) {}
    ScaledFont(const ScaledFont&) = delete;
    ScaledFont& operator=(const ScaledFont&) = delete;
    ~ScaledFont();

    //! The scaled font of `from`; `from` itself when it can't be made
    XftFont* get(::Display* display, XftFont* from);

    double get_factor() const { return factor; }

  private:
    void close();

    double factor;
    XftFont* base = nullptr;
    XftFont* scaled = nullptr;
    ::Display* opened_on = nullptr;
    unsigned serial = 0;
};

} // namespace tiny
