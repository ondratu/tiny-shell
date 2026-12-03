#include <gtest/gtest.h>

#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "helpers.h"
#include "wm/session_status.h"

namespace fs = std::filesystem;

namespace {

TEST(SessionStatusTest,
     the_icons_are_found_in_the_local_directory_that_the_variable_leaves_out)
{
    const fs::path root = fs::temp_directory_path() /
                          ("tiny-tray-icons" + std::to_string(getpid()));
    fs::remove_all(root);
    const fs::path icon = root / "local" / "pixmaps" / "tiny-test-tray.png";
    fs::create_directories(icon.parent_path());
    std::ofstream(icon) << "x";
    const EnvVar data_home("XDG_DATA_HOME", (root / "home").string());
    const EnvVar data_dirs("XDG_DATA_DIRS", (root / "system").string());
    const EnvVar home("HOME", root.string());

    const auto theme = tiny::wm::tray_icon_theme((root / "local").string());

    EXPECT_EQ(theme->find("tiny-test-tray", 22), icon.string());
    fs::remove_all(root);
}

} // namespace
