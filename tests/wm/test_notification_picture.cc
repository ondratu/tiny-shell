#include <gtest/gtest.h>

#include <sys/stat.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include "wm/notification_picture.h"
#include "xdg/icon_theme.h"

using tiny::wm::Notification;
using tiny::wm::notification_image_data;
using tiny::wm::notification_pictures;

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

//! The picture of a result; a failure of the test and an empty picture when
//! there is none
const tiny::image::Image& got(const std::optional<tiny::image::Image>& picture)
{
    static const tiny::image::Image none;
    if (!picture.has_value()) {
        ADD_FAILURE() << "there is no picture";
        return none;
    }
    return *picture;
}

//! `count` pixels of R G B (A)
std::string pixels(size_t count, size_t channels, char value = '\x7F')
{
    return std::string(count * channels, value);
}

class NotificationPictureTest : public ::testing::Test {
  protected:
    NotificationPictureTest()
    {
        char pattern[] = "/tmp/tiny-note-XXXXXX";
        dir = mkdtemp(pattern);
        write_svg(dir / "icons/mail.svg", "#ff0000");
        write_svg(dir / "icons/firefox.svg", "#00ff00");
        write_svg(dir / "elsewhere/outside.svg", "#0000ff");
        theme = std::make_unique<tiny::xdg::IconTheme>(
                std::vector<std::string>{},
                std::vector<std::string>{(dir / "icons").string()});
    }

    ~NotificationPictureTest() override { std::filesystem::remove_all(dir); }

    //! The icon names of the desktop files
    static std::string icon_of(const std::string& id)
    {
        return id == "firefox.desktop" ? "firefox" : std::string();
    }

    tiny::wm::NotificationPictures pictures(const Notification& note)
    {
        return notification_pictures(note, *theme, icon_of, 32, 16);
    }

    //! The color in the middle
    static uint32_t color(const std::optional<tiny::image::Image>& picture)
    {
        return picture ? got(picture).at(got(picture).width / 2,
                                         got(picture).height / 2)
                       : 0;
    }

    std::filesystem::path dir;
    std::unique_ptr<tiny::xdg::IconTheme> theme;
};

} // namespace

TEST(NotificationImageData, a_picture_with_alpha_is_read)
{
    // R G B A of the first pixel, then a half transparent white one
    const std::string data("\xFF\x00\x00\xFF\xFF\xFF\xFF\x80", 8);
    const auto picture = notification_image_data(2, 1, 8, true, 8, 4, data);
    ASSERT_TRUE(picture.has_value());
    ASSERT_TRUE(got(picture).valid());
    EXPECT_EQ(got(picture).width, 2);
    EXPECT_EQ(got(picture).at(0, 0), 0xFFFF0000u);
    // premultiplied: half of the white
    EXPECT_EQ(got(picture).at(1, 0), 0x80808080u);
}

TEST(NotificationImageData, a_picture_without_alpha_is_opaque)
{
    const std::string data("\x00\xFF\x00", 3);
    const auto picture = notification_image_data(1, 1, 3, false, 8, 3, data);
    ASSERT_TRUE(picture.has_value());
    EXPECT_EQ(got(picture).at(0, 0), 0xFF00FF00u);
}

TEST(NotificationImageData, the_padding_of_rows_is_skipped)
{
    // two rows of one pixel, the rows are 4 bytes apart, the last has no
    // padding (as the specification allows)
    const std::string data("\x01\x02\x03\x00\x04\x05\x06", 7);
    const auto picture = notification_image_data(1, 2, 4, false, 8, 3, data);
    ASSERT_TRUE(picture.has_value());
    EXPECT_EQ(got(picture).at(0, 0), 0xFF010203u);
    EXPECT_EQ(got(picture).at(0, 1), 0xFF040506u);
}

TEST(NotificationImageData, a_bad_picture_is_nothing)
{
    const std::string ok = pixels(4, 4);
    EXPECT_TRUE(notification_image_data(2, 2, 8, true, 8, 4, ok));
    // sizes that make no picture
    EXPECT_FALSE(notification_image_data(0, 2, 8, true, 8, 4, ok));
    EXPECT_FALSE(notification_image_data(2, -1, 8, true, 8, 4, ok));
    // only 8 bits are in the specification
    EXPECT_FALSE(notification_image_data(2, 2, 8, true, 16, 4, ok));
    // the channels do not match the alpha
    EXPECT_FALSE(notification_image_data(2, 2, 8, true, 8, 3, ok));
    EXPECT_FALSE(notification_image_data(2, 2, 6, false, 8, 4, ok));
    // a row shorter than its pixels
    EXPECT_FALSE(notification_image_data(2, 2, 7, true, 8, 4, ok));
    // less data than the rows say
    EXPECT_FALSE(notification_image_data(2, 2, 8, true, 8, 4, pixels(3, 4)));
    // the rowstride that makes the sum overflow
    EXPECT_FALSE(notification_image_data(2, 2, 2147483647, true, 8, 4, ok));
}

TEST(NotificationImageData, a_big_picture_is_nothing)
{
    const int side = tiny::wm::notification_limit::image_side;
    const auto big = [](int width, int height) {
        return notification_image_data(
                width, height, width * 4, true, 8, 4,
                pixels(static_cast<size_t>(width) * static_cast<size_t>(height),
                       4));
    };
    EXPECT_TRUE(big(side, side));
    EXPECT_FALSE(big(side + 1, 1));
    EXPECT_FALSE(big(1, side + 1));
}

TEST_F(NotificationPictureTest, the_picture_of_the_program_wins)
{
    Notification note;
    note.image = got(notification_image_data(1, 1, 3, false, 8, 3,
                                             std::string("\x00\x00\xFF", 3)));
    note.icon = "mail";
    note.desktop_entry = "firefox";
    const auto rv = pictures(note);
    ASSERT_TRUE(rv.image.has_value());
    // the picture is scaled to the side
    EXPECT_EQ(got(rv.image).width, 32);
    EXPECT_EQ(color(rv.image), 0xFF0000FFu);
    // the small one is the icon of the program
    ASSERT_TRUE(rv.app.has_value());
    EXPECT_EQ(got(rv.app).width, 16);
    EXPECT_EQ(color(rv.app), 0xFF00FF00u);
}

TEST_F(NotificationPictureTest, the_name_of_an_icon_is_the_second_choice)
{
    Notification note;
    note.icon = "mail";
    note.desktop_entry = "firefox";
    const auto rv = pictures(note);
    EXPECT_EQ(color(rv.image), 0xFFFF0000u);
    EXPECT_EQ(color(rv.app), 0xFF00FF00u);
}

TEST_F(NotificationPictureTest, the_icon_of_the_program_is_the_last_choice)
{
    Notification note;
    note.desktop_entry = "firefox";
    const auto rv = pictures(note);
    ASSERT_TRUE(rv.image.has_value());
    EXPECT_EQ(color(rv.image), 0xFF00FF00u);
    EXPECT_EQ(got(rv.image).width, 32);
    // it is not shown twice
    EXPECT_FALSE(rv.app);
}

TEST_F(NotificationPictureTest, a_program_is_found_by_its_name_too)
{
    Notification note;
    note.app_name = "Firefox";
    note.icon = "mail";
    const auto rv = pictures(note);
    EXPECT_EQ(color(rv.app), 0xFF00FF00u);
    // without an icon of its own the icon of the program is big
    Notification bare;
    bare.app_name = "Firefox";
    EXPECT_EQ(color(pictures(bare).image), 0xFF00FF00u);
}

TEST_F(NotificationPictureTest, the_icon_of_the_program_is_not_shown_twice)
{
    Notification note;
    note.icon = "firefox";
    note.desktop_entry = "firefox";
    const auto rv = pictures(note);
    EXPECT_EQ(color(rv.image), 0xFF00FF00u);
    EXPECT_FALSE(rv.app);
}

TEST_F(NotificationPictureTest, odd_names_are_no_icons)
{
    Notification note;
    for (const char* name : {"..", ".", "mail/", ".hidden"}) {
        note.icon = name;
        EXPECT_FALSE(pictures(note).image) << name;
    }
}

TEST_F(NotificationPictureTest, a_path_is_no_icon)
{
    Notification note;
    note.icon = (dir / "elsewhere/outside.svg").string();
    EXPECT_FALSE(pictures(note).image);
    note.icon = "../elsewhere/outside";
    EXPECT_FALSE(pictures(note).image);
    // an unknown name is nothing as well
    note.icon = "no-such-icon";
    const auto rv = pictures(note);
    EXPECT_FALSE(rv.image);
    EXPECT_FALSE(rv.app);
}

TEST_F(NotificationPictureTest, a_file_that_is_no_file_is_not_read)
{
    // a pipe would stop the loop that reads it
    const auto fifo = dir / "icons/pipe.svg";
    ASSERT_EQ(mkfifo(fifo.c_str(), 0600), 0);
    Notification note;
    note.icon = "pipe";
    EXPECT_FALSE(pictures(note).image);
}

TEST_F(NotificationPictureTest, a_link_to_a_pipe_is_not_read_either)
{
    const auto fifo = dir / "elsewhere/pipe";
    ASSERT_EQ(mkfifo(fifo.c_str(), 0600), 0);
    std::filesystem::create_symlink(fifo, dir / "icons/linked.svg");
    Notification note;
    note.icon = "linked";
    EXPECT_FALSE(pictures(note).image);
}

TEST_F(NotificationPictureTest, a_link_to_a_file_is_read)
{
    std::filesystem::create_symlink(dir / "elsewhere/outside.svg",
                                    dir / "icons/linked.svg");
    Notification note;
    note.icon = "linked";
    EXPECT_EQ(color(pictures(note).image), 0xFF0000FFu);
}
