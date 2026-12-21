#include <gtest/gtest.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "wm/gtk_theme.h"

using tiny::wm::valid_gtk_theme;

TEST(GtkThemeTest, a_name_of_a_theme_is_a_name_of_a_directory)
{
    EXPECT_TRUE(valid_gtk_theme("Adwaita-dark"));
    EXPECT_TRUE(valid_gtk_theme("Some Theme"));
    EXPECT_FALSE(valid_gtk_theme(""));
    EXPECT_FALSE(valid_gtk_theme("../Adwaita"));
    EXPECT_FALSE(valid_gtk_theme("a/b"));
    EXPECT_FALSE(valid_gtk_theme(".hidden"));
    EXPECT_FALSE(valid_gtk_theme("two\nlines"));
    EXPECT_FALSE(valid_gtk_theme(std::string(200, 'a')));
}

TEST(GtkThemeTest, the_installed_themes_are_the_directories_with_a_style_sheet)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() /
                          ("tiny-gtk-themes-" + std::to_string(getpid()));
    const auto sheet = [&](const fs::path& theme) {
        fs::create_directories(theme / "gtk-3.0");
        std::ofstream(theme / "gtk-3.0/gtk.css") << "\n";
    };
    sheet(root / "share/themes/Alpha");
    sheet(root / "home/.themes/Beta");
    sheet(root / "home/.themes/Alpha");                  // twice
    fs::create_directories(root / "share/themes/Icons"); // no style sheet
    std::ofstream(root / "share/themes/Icons/index.theme") << "\n";
    fs::create_directories(root / "share/themes/Gtk4Only/gtk-4.0");
    sheet(root / "target/Real");
    fs::create_directory_symlink(root / "target/Real",
                                 root / "home/.themes/Linked");

    const auto names = tiny::wm::installed_gtk_themes(
            {(root / "share").string(), (root / "nothing").string()},
            (root / "home").c_str());

    EXPECT_EQ(names, (std::vector<std::string>{"Alpha", "Beta", "Linked"}));
    fs::remove_all(root);
}
