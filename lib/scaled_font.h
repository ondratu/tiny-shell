#pragma once

#include <X11/Xft/Xft.h>

namespace tiny {

/**
 * @short Open the font `base` in `factor` times its size.
 *
 * The matched pattern of `base` with another pixel size, so the family and
 * the style stay. Returns nothing when there is no `base`, it has no pixel
 * size or the font can't be opened; the caller closes the font.
 */
XftFont* open_scaled_font(::Display* display, const XftFont* base,
                          double factor);

/**
 * @short A font `factor` times the size of another one, opened when it is
 * wanted.
 *
 * It is made from the font that `get()` is given, and again when that is
 * another font (a new theme) or the display was opened again. The font is
 * told by its pattern, which is kept: a closed font can leave its address to
 * another one.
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
    FcPattern* base = nullptr; //!< the pattern of the font it is made from
    XftFont* scaled = nullptr;
    ::Display* opened_on = nullptr;
    unsigned serial = 0;
};

/**
 * @short The size of the caption, the small text of the shell, as a multiple
 * of the chosen font size.
 *
 * Which texts are a caption is in "Sizes of text" of
 * doc/developers/ui-guidelines.md.
 */
inline constexpr double caption_scale = 0.818;

/// The caption font made from the font of a style (see `caption_scale`).
class CaptionFont : public ScaledFont {
  public:
    CaptionFont(): ScaledFont(caption_scale) {}
};

} // namespace tiny
