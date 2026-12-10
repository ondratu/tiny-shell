#include "helpers.h"

#include <fontconfig/fontconfig.h>

#include "scaled_font.h"

namespace {

double pixel_size(const XftFont* font)
{
    double pixels = 0;
    // a font without the size would make the comparisons pass with zeros
    EXPECT_EQ(FcPatternGetDouble(font->pattern, FC_PIXEL_SIZE, 0, &pixels),
              FcResultMatch);
    return pixels;
}

} // namespace

TEST(ScaledFontTest, a_scaled_font_has_the_size_times_the_factor)
{
    const WidgetFont font;
    const XftFont* base = tiny::theme.widget.get_font();
    XftFont* small = tiny::open_scaled_font(tiny::get_display(), base, 0.5);
    ASSERT_NE(small, nullptr);

    EXPECT_NEAR(pixel_size(small), pixel_size(base) * 0.5, 0.01);
    EXPECT_LT(small->height, base->height);
    XftFontClose(tiny::get_display(), small);
}

TEST(ScaledFontTest, the_font_is_opened_once_and_again_for_another_base)
{
    const WidgetFont font;
    XftFont* base = tiny::theme.widget.get_font();
    tiny::ScaledFont scaled(0.5);

    const XftFont* first = scaled.get(tiny::get_display(), base);
    ASSERT_NE(first, nullptr);
    EXPECT_NE(first, base);
    EXPECT_EQ(scaled.get(tiny::get_display(), base), first); // kept

    // another base font (a new theme) makes a new one from it
    XftFont* other = tiny::open_scaled_font(tiny::get_display(), base, 2);
    ASSERT_NE(other, nullptr);
    const XftFont* second = scaled.get(tiny::get_display(), other);
    EXPECT_NEAR(pixel_size(second), pixel_size(base), 0.01);
    XftFontClose(tiny::get_display(), other);
}

TEST(ScaledFontTest, another_font_at_the_address_of_a_closed_one_is_new)
{
    const WidgetFont font;
    const XftFont* base = tiny::theme.widget.get_font();
    XftFont* other = tiny::open_scaled_font(tiny::get_display(), base, 2);
    ASSERT_NE(other, nullptr);
    tiny::ScaledFont scaled(0.5);

    // the memory of a closed font holds another one later
    XftFont place = *base;
    scaled.get(tiny::get_display(), &place);
    place = *other;
    const XftFont* second = scaled.get(tiny::get_display(), &place);
    EXPECT_NEAR(pixel_size(second), pixel_size(other) * 0.5, 0.01);
    XftFontClose(tiny::get_display(), other);
}

TEST(ScaledFontTest, no_base_font_is_no_font)
{
    tiny::ScaledFont scaled(0.5);

    EXPECT_EQ(scaled.get(tiny::get_display(), nullptr), nullptr);
    EXPECT_EQ(tiny::open_scaled_font(tiny::get_display(), nullptr, 0.5),
              nullptr);
}

TEST(ScaledFontTest, the_caption_is_the_small_text_of_gnome)
{
    const WidgetFont font;
    const XftFont* base = tiny::theme.widget.get_font();
    tiny::CaptionFont caption;

    EXPECT_DOUBLE_EQ(caption.get_factor(), 0.818); // 9 points of 11
    EXPECT_NEAR(pixel_size(caption.get(tiny::get_display(),
                                       tiny::theme.widget.get_font())),
                pixel_size(base) * 0.818, 0.01);
}
