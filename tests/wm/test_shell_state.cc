#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "wm/shell_state.h"

using tiny::wm::read_state;
using tiny::wm::ShellState;
using tiny::wm::state_file;
using tiny::wm::write_state;

namespace fs = std::filesystem;

namespace {

class ShellStateTest : public ::testing::Test {
  protected:
    void SetUp() override
    {
        char path[] = "/tmp/tiny-state-XXXXXX";
        ASSERT_NE(mkdtemp(path), nullptr);
        dir = path;
    }

    void TearDown() override { fs::remove_all(dir); }

    std::string dir;
};

} // namespace

TEST(ShellStateFileTest, the_file_is_in_the_state_directory_of_the_user)
{
    EXPECT_EQ(state_file("/s", "/home/a"), "/s/tiny-shell/state.ini");
    EXPECT_EQ(state_file("/s/", "/home/a"), "/s/tiny-shell/state.ini");
    EXPECT_EQ(state_file(nullptr, "/home/a"),
              "/home/a/.local/state/tiny-shell/state.ini");
    // a relative directory is not one
    EXPECT_EQ(state_file("s", "/home/a"),
              "/home/a/.local/state/tiny-shell/state.ini");
    EXPECT_EQ(state_file("", ""), "");
    EXPECT_EQ(state_file(nullptr, nullptr), "");
}

TEST_F(ShellStateTest, a_missing_or_wrong_file_gives_the_defaults)
{
    EXPECT_FALSE(read_state(dir + "/none.ini").notifications_quiet);
    std::ofstream(dir + "/bad.ini") << "[notifications]\nquiet = maybe\n";
    EXPECT_FALSE(read_state(dir + "/bad.ini").notifications_quiet);
}

TEST_F(ShellStateTest, the_state_is_written_and_read_back)
{
    const std::string file = dir + "/a/b/state.ini";
    ASSERT_TRUE(write_state(file, ShellState{true}));
    EXPECT_TRUE(read_state(file).notifications_quiet);
    ASSERT_TRUE(write_state(file, ShellState{false}));
    EXPECT_FALSE(read_state(file).notifications_quiet);
    // no temporary file is left
    int files = 0;
    for (const auto& entry : fs::directory_iterator(dir + "/a/b")) {
        (void)entry;
        ++files;
    }
    EXPECT_EQ(files, 1);
}

TEST_F(ShellStateTest, a_file_that_can_not_be_written_is_told)
{
    std::ofstream(dir + "/file") << "x";
    EXPECT_FALSE(write_state(dir + "/file/state.ini", ShellState{true}));
    EXPECT_FALSE(write_state("state.ini", ShellState{true}));
}
