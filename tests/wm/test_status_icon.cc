#include "wm_helpers.h"

#include <sys/stat.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include "wm/status_icon.h"
#include "wm/symbolic_icons.h"
#include "xdg/icon_theme.h"

using tiny::wm::status_icon_file;
using tiny::wm::status_icon_image;
using tiny::wm::StatusItem;

namespace {

//! A square of one color
void write_svg(const std::filesystem::path& file, const std::string& color)
{
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file) << "<svg xmlns=\"http://www.w3.org/2000/svg\" "
                           "width=\"8\" height=\"8\"><rect width=\"8\" "
                           "height=\"8\" fill=\""
                        << color << "\"/></svg>\n";
}

class StatusIconTest : public ::testing::Test {
  protected:
    StatusIconTest()
    {
        char pattern[] = "/tmp/tiny-status-XXXXXX";
        dir = mkdtemp(pattern);
        write_svg(dir / "system/plain.svg", "#ff0000");
        write_svg(dir / "system/only-symbolic.svg", "#000000");
        write_svg(dir / "own/mine.svg", "#00ff00");
        write_svg(dir / "themed/hicolor/scalable/apps/deep.svg", "#0000ff");
        write_svg(dir / "data/tiny-shell/icons/white/"
                        "application-x-executable.svg",
                  "#ffffff");
        write_svg(dir / "data/tiny-shell/icons/white/"
                        "application-x-executable-symbolic.svg",
                  "#ffffff");
        theme = std::make_unique<tiny::xdg::IconTheme>(
                std::vector<std::string>{},
                std::vector<std::string>{(dir / "system").string()});
        symbols = std::make_unique<tiny::wm::SymbolicIcons>(
                tiny::get_display(), root_window(),
                std::vector<std::string>{(dir / "data").string()});
    }

    ~StatusIconTest() override { std::filesystem::remove_all(dir); }

    std::string file(const std::string& name, const std::string& own = "")
    {
        return status_icon_file(name, own, *theme, 16);
    }

    //! The color in the middle of the picture of the item, 0 without one
    uint32_t color(const StatusItem& item)
    {
        const auto picture =
                status_icon_image(item, 16, *theme, *symbols, 0x123456);
        if (!picture) {
            return 0;
        }
        EXPECT_EQ(picture->width, 16);
        return picture->at(8, 8);
    }

    static tiny::image::Image pixel(uint32_t argb)
    {
        tiny::image::Image rv;
        rv.width = 1;
        rv.height = 1;
        rv.pixels = {argb};
        return rv;
    }

    std::filesystem::path dir;
    std::unique_ptr<tiny::xdg::IconTheme> theme;
    std::unique_ptr<tiny::wm::SymbolicIcons> symbols;
};

TEST_F(StatusIconTest, a_name_is_looked_for_in_the_theme)
{
    EXPECT_EQ(file("plain"), (dir / "system/plain.svg").string());
    EXPECT_EQ(file("only"), (dir / "system/only-symbolic.svg").string());
    EXPECT_EQ(file("none"), "");
    EXPECT_EQ(file(""), "");
}

TEST_F(StatusIconTest, a_path_is_the_file_itself)
{
    const std::string own = (dir / "own/mine.svg").string();
    EXPECT_EQ(file(own), own);
    EXPECT_EQ(file((dir / "own/none.svg").string()), "");
    EXPECT_EQ(file("../system/plain"), "");
}

TEST_F(StatusIconTest, a_pipe_is_never_read)
{
    const std::string pipe = (dir / "own/pipe.svg").string();
    ASSERT_EQ(mkfifo(pipe.c_str(), 0600), 0);
    EXPECT_EQ(file(pipe), "");
    EXPECT_EQ(file("pipe", (dir / "own").string()), "");
}

TEST_F(StatusIconTest, the_directory_of_the_item_comes_first)
{
    EXPECT_EQ(file("mine", (dir / "own").string()),
              (dir / "own/mine.svg").string());
    EXPECT_EQ(file("deep", (dir / "themed").string()),
              (dir / "themed/hicolor/scalable/apps/deep.svg").string());
    EXPECT_EQ(file("plain", (dir / "own").string()),
              (dir / "system/plain.svg").string());
    EXPECT_EQ(file("mine", "own"), ""); // a relative one is not used
}

TEST_F(StatusIconTest, the_name_wins_over_the_pixels)
{
    StatusItem item;
    item.icon = pixel(0xff111111);
    EXPECT_EQ(color(item), 0xff111111u);
    item.icon_name = "plain";
    EXPECT_EQ(color(item), 0xffff0000u);
    item.icon_name = "none";
    EXPECT_EQ(color(item), 0xff111111u);
}

TEST_F(StatusIconTest, a_symbolic_icon_has_the_color_of_the_text)
{
    StatusItem item;
    item.icon_name = "only";
    EXPECT_EQ(color(item), 0xff123456u);
}

TEST_F(StatusIconTest, attention_shows_the_attention_icon)
{
    StatusItem item;
    item.icon = pixel(0xff111111);
    item.attention_icon = pixel(0xff222222);
    EXPECT_EQ(color(item), 0xff111111u);
    item.status = "NeedsAttention";
    EXPECT_EQ(color(item), 0xff222222u);
    item.attention_icon_name = "plain";
    EXPECT_EQ(color(item), 0xffff0000u);
    item.attention_icon_name.clear();
    item.attention_icon = {};
    EXPECT_EQ(color(item), 0xff111111u);
}

TEST_F(StatusIconTest, an_item_with_nothing_gets_the_icon_of_an_application)
{
    StatusItem item;
    item.icon_name = (dir / "own").string(); // a directory
    EXPECT_EQ(color(item), 0xff123456u);
    symbols = std::make_unique<tiny::wm::SymbolicIcons>(
            tiny::get_display(), root_window(), std::vector<std::string>{});
    EXPECT_EQ(color(item), 0u);
}

TEST_F(StatusIconTest, a_file_that_is_no_picture_leaves_the_pixels)
{
    std::ofstream(dir / "system/broken.svg") << "not a picture";
    theme = std::make_unique<tiny::xdg::IconTheme>(
            std::vector<std::string>{},
            std::vector<std::string>{(dir / "system").string()});
    StatusItem item;
    item.icon_name = "broken";
    item.icon = pixel(0xff111111);
    EXPECT_EQ(color(item), 0xff111111u);
}

} // namespace
