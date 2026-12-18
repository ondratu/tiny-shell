#include <gtest/gtest.h>

#include <X11/Xatom.h>
#include <X11/Xft/Xft.h>
#include <X11/Xresource.h>

#include <string>
#include <vector>

#include "display.h"
#include "style.h"
#include "wm/xresources.h"

using tiny::wm::merge_resources;
using tiny::wm::ResourceChange;
using tiny::wm::xft_resources;
using tiny::wm::XftOption;
using Changes = std::vector<ResourceChange>;

TEST(XResourcesTest, a_resource_that_is_there_is_replaced_and_the_others_stay)
{
    const std::string text = merge_resources(
            "*background: white\nXft.antialias: 1\nXft.dpi: 96\n",
            {{"Xft.antialias", "0"}});

    EXPECT_EQ(text, "*background: white\nXft.dpi: 96\nXft.antialias:\t0\n");
}

TEST(XResourcesTest, a_new_resource_comes_at_the_end_of_text_without_a_newline)
{
    EXPECT_EQ(merge_resources("a: b", {{"Xft.rgba", "rgb"}}),
              "a: b\nXft.rgba:\trgb\n");
    EXPECT_EQ(merge_resources("", {{"Xft.rgba", "rgb"}}), "Xft.rgba:\trgb\n");
}

TEST(XResourcesTest, an_empty_value_removes_the_resource)
{
    EXPECT_EQ(merge_resources("Xft.rgba:\tbgr\nXft.dpi: 96\n",
                              {{"Xft.rgba", ""}}),
              "Xft.dpi: 96\n");
}

TEST(XResourcesTest, the_name_is_the_whole_text_before_the_colon)
{
    // another name that starts the same, a comment and a line without a colon
    const std::string kept =
            "Xft.antialiasing: x\n! Xft.antialias: 1\nnonsense\n";

    EXPECT_EQ(merge_resources(kept, {{"Xft.antialias", "1"}}),
              kept + "Xft.antialias:\t1\n");
}

TEST(XResourcesTest, antialiasing_is_a_number)
{
    EXPECT_EQ(xft_resources(XftOption::Antialias, "yes"),
              (Changes{{"Xft.antialias", "1"}}));
    EXPECT_EQ(xft_resources(XftOption::Antialias, "no"),
              (Changes{{"Xft.antialias", "0"}}));
    EXPECT_EQ(xft_resources(XftOption::Antialias, ""),
              (Changes{{"Xft.antialias", ""}}));
}

TEST(XResourcesTest, hinting_sets_the_switch_and_the_style)
{
    EXPECT_EQ(xft_resources(XftOption::Hinting, "none"),
              (Changes{{"Xft.hinting", "0"}, {"Xft.hintstyle", "hintnone"}}));
    EXPECT_EQ(xft_resources(XftOption::Hinting, "slight"),
              (Changes{{"Xft.hinting", "1"}, {"Xft.hintstyle", "hintslight"}}));
    EXPECT_EQ(xft_resources(XftOption::Hinting, ""),
              (Changes{{"Xft.hinting", ""}, {"Xft.hintstyle", ""}}));
}

TEST(XResourcesTest, the_subpixel_order_is_kept_as_it_is)
{
    EXPECT_EQ(xft_resources(XftOption::Rgba, "vbgr"),
              (Changes{{"Xft.rgba", "vbgr"}}));
}

namespace {

std::string resource_manager()
{
    ::Display* display = tiny::get_display();
    Atom type = None;
    int format = 0;
    unsigned long count = 0;
    unsigned long left = 0;
    unsigned char* data = nullptr;
    std::string text;
    if (XGetWindowProperty(display, RootWindow(display, 0), XA_RESOURCE_MANAGER,
                           0, 1L << 20, False, XA_STRING, &type, &format,
                           &count, &left, &data) == Success &&
        data != nullptr) {
        text.assign(reinterpret_cast<const char*>(data), count);
        XFree(data);
    }
    return text;
}

void set_resource_manager(const std::string& text)
{
    ::Display* display = tiny::get_display();
    XChangeProperty(display, RootWindow(display, 0), XA_RESOURCE_MANAGER,
                    XA_STRING, 8, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(text.data()),
                    static_cast<int>(text.size()));
    XSync(display, False);
}

} // namespace

//! The test of a program that gets the resources: the database that
//! `publish_resources` gives the display is freed at the end
class XResourcesDisplayTest : public ::testing::Test {
  protected:
    void TearDown() override
    {
        tiny::wm::release_resources(tiny::get_display());
    }
};

TEST_F(XResourcesDisplayTest, the_changes_go_to_the_property_of_the_root_window)
{
    const std::string before = resource_manager();
    set_resource_manager("*font: fixed\nXft.rgba: bgr\n");

    EXPECT_TRUE(tiny::wm::publish_resources(
            tiny::get_display(),
            {{"Xft.rgba", "rgb"}, {"Xft.antialias", "0"}}));
    EXPECT_EQ(resource_manager(),
              "*font: fixed\nXft.rgba:\trgb\nXft.antialias:\t0\n");
    // Xft of this connection asks Xlib, which has the old text unless told
    const char* rgba = XGetDefault(tiny::get_display(), "Xft", "rgba");
    ASSERT_NE(rgba, nullptr);
    EXPECT_STREQ(rgba, "rgb");

    set_resource_manager(before);
}

TEST_F(XResourcesDisplayTest, a_missing_property_starts_a_new_one)
{
    const std::string before = resource_manager();
    ::Display* display = tiny::get_display();
    XDeleteProperty(display, RootWindow(display, 0), XA_RESOURCE_MANAGER);

    EXPECT_TRUE(tiny::wm::publish_resources(display, {{"Xft.rgba", "rgb"}}));
    EXPECT_EQ(resource_manager(), "Xft.rgba:\trgb\n");

    set_resource_manager(before);
}

TEST(XResourcesTest, the_configuration_gives_the_resources_that_it_sets)
{
    tiny::wm::Config config;
    EXPECT_TRUE(tiny::wm::xft_resources(config).empty());

    config.xft_antialias = "no";
    config.xft_rgba = "bgr";
    EXPECT_EQ(tiny::wm::xft_resources(config),
              (Changes{{"Xft.antialias", "0"}, {"Xft.rgba", "bgr"}}));

    config.xft_hinting = "full";
    EXPECT_EQ(tiny::wm::xft_resources(config).size(), 4u);
}

TEST(XResourcesTest, the_dpi_follows_the_scale)
{
    using tiny::wm::dpi_resources;
    EXPECT_EQ(dpi_resources(1), (Changes{{"Xft.dpi", "96"}}));
    EXPECT_EQ(dpi_resources(1.25), (Changes{{"Xft.dpi", "120"}}));
    EXPECT_EQ(dpi_resources(1.5), (Changes{{"Xft.dpi", "144"}}));
    EXPECT_EQ(dpi_resources(2), (Changes{{"Xft.dpi", "192"}}));
    EXPECT_EQ(dpi_resources(2.5), (Changes{{"Xft.dpi", "240"}}));
    EXPECT_EQ(dpi_resources(1.1), (Changes{{"Xft.dpi", "106"}}));
}

TEST_F(XResourcesDisplayTest, the_dpi_is_read_from_the_resources_of_the_display)
{
    const std::string before = resource_manager();
    ::Display* display = tiny::get_display();
    set_resource_manager("");
    ASSERT_TRUE(tiny::wm::publish_resources(display, {}));
    EXPECT_EQ(tiny::wm::xft_dpi(display, 96), 96);
    EXPECT_EQ(tiny::wm::xft_dpi(display, 120), 120);

    ASSERT_TRUE(tiny::wm::publish_resources(display, {{"Xft.dpi", "144"}}));
    EXPECT_EQ(tiny::wm::xft_dpi(display, 96), 144);

    // what is not a sensible number is not used
    for (const char* bad : {"abc", "0", "-5", "5000", "120dpi"}) {
        ASSERT_TRUE(tiny::wm::publish_resources(display, {{"Xft.dpi", bad}}));
        EXPECT_EQ(tiny::wm::xft_dpi(display, 96), 96) << bad;
    }

    set_resource_manager(before);
}

TEST_F(XResourcesDisplayTest, the_fonts_of_the_shell_do_not_follow_xft_dpi)
{
    const std::string before = resource_manager();
    ::Display* display = tiny::get_display();
    ASSERT_TRUE(tiny::wm::publish_resources(display, {{"Xft.dpi", "192"}}));

    // 12 points are 16 pixels at 96 dpi, and the shell scales the points
    auto pixels = [&](const std::string& name) {
        XftFont* font = XftFontOpenName(display, 0, name.c_str());
        double rv = 0;
        if (font != nullptr) {
            FcPatternGetDouble(font->pattern, FC_PIXEL_SIZE, 0, &rv);
            XftFontClose(display, font);
        }
        return rv;
    };
    EXPECT_DOUBLE_EQ(pixels(tiny::xft_name("sans", 12)), 16);
    EXPECT_DOUBLE_EQ(pixels("sans-12"), 32); // what the programs get

    set_resource_manager(before);
}

TEST_F(XResourcesDisplayTest, the_database_of_the_connection_can_be_released)
{
    const std::string before = resource_manager();
    ::Display* display = tiny::get_display();
    ASSERT_TRUE(tiny::wm::publish_resources(display, {{"Xft.dpi", "144"}}));
    ASSERT_NE(XrmGetDatabase(display), nullptr);

    tiny::wm::release_resources(display);
    EXPECT_EQ(XrmGetDatabase(display), nullptr);
    tiny::wm::release_resources(display); // nothing left: harmless

    set_resource_manager(before);
}

namespace {

tiny::wm::Config xft(const char* antialias, const char* hinting,
                     const char* rgba)
{
    tiny::wm::Config config;
    config.xft_antialias = antialias;
    config.xft_hinting = hinting;
    config.xft_rgba = rgba;
    return config;
}

} // namespace

TEST(XftReloadTest, options_that_did_not_change_publish_nothing)
{
    EXPECT_TRUE(tiny::wm::xft_reload_changes(xft("yes", "", "rgb"),
                                             xft("yes", "", "rgb"))
                        .empty());
    EXPECT_TRUE(tiny::wm::xft_reload_changes(xft("", "", ""), xft("", "", ""))
                        .empty());
}

TEST(XftReloadTest, a_changed_option_publishes_all_that_are_set_now)
{
    const Changes changes = tiny::wm::xft_reload_changes(
            xft("yes", "", ""), xft("yes", "full", ""));

    EXPECT_EQ(changes, xft_resources(xft("yes", "full", "")));
}

TEST(XftReloadTest, an_option_that_is_not_set_any_more_removes_its_resources)
{
    const Changes changes = tiny::wm::xft_reload_changes(xft("yes", "full", ""),
                                                         xft("yes", "", ""));

    Changes expected = xft_resources(xft("yes", "", ""));
    for (auto& change : xft_resources(XftOption::Hinting, "")) {
        expected.push_back(std::move(change));
    }
    EXPECT_EQ(changes, expected);
    EXPECT_FALSE(xft_resources(XftOption::Hinting, "").empty());
}

TEST(XftReloadTest, an_option_that_was_never_set_removes_nothing)
{
    const Changes changes =
            tiny::wm::xft_reload_changes(xft("", "", ""), xft("yes", "", ""));

    EXPECT_EQ(changes, xft_resources(XftOption::Antialias, "yes"));
}
