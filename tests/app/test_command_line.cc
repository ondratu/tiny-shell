#include <gtest/gtest.h>

#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "app/command_line.h"

namespace fs = std::filesystem;
using tiny::app::arguments_of;
using tiny::app::load_user_config;
using tiny::app::no_arguments;
using Strings = std::vector<std::string>;

namespace {

//! A file that a program writes to, read back after it
class Capture {
  public:
    Capture(): file(std::tmpfile()) {}
    Capture(const Capture&) = delete;
    Capture& operator=(const Capture&) = delete;
    ~Capture() { std::fclose(file); }

    std::FILE* get() const { return file; }

    std::string text() const
    {
        std::string rv;
        std::fseek(file, 0, SEEK_SET);
        char buffer[256];
        for (size_t n = 0;
             (n = std::fread(buffer, 1, sizeof buffer, file)) > 0;) {
            rv.append(buffer, n);
        }
        return rv;
    }

  private:
    std::FILE* file;
};

//! The environment of the user changed for a test and put back after it
class ConfigEnvironmentTest : public ::testing::Test {
  protected:
    void SetUp() override
    {
        root = fs::temp_directory_path() /
               ("tiny-cli" + std::to_string(getpid()));
        fs::remove_all(root);
        fs::create_directories(root / "home");
        keep("XDG_CONFIG_HOME");
        keep("XDG_CONFIG_DIRS");
        keep("HOME");
        setenv("XDG_CONFIG_HOME", (root / "home").c_str(), 1);
        setenv("XDG_CONFIG_DIRS", (root / "etc").c_str(), 1);
        setenv("HOME", root.c_str(), 1);
    }

    void TearDown() override
    {
        for (const auto& [name, value] : saved) {
            if (value.first) {
                setenv(name.c_str(), value.second.c_str(), 1);
            } else {
                unsetenv(name.c_str());
            }
        }
        fs::remove_all(root);
    }

    void write(const fs::path& file, const std::string& text)
    {
        fs::create_directories(file.parent_path());
        std::ofstream(file) << text;
    }

    fs::path root;

  private:
    void keep(const char* name)
    {
        const char* value = std::getenv(name);
        saved.emplace_back(name,
                           std::make_pair(value != nullptr,
                                          std::string(value ? value : "")));
    }

    std::vector<std::pair<std::string, std::pair<bool, std::string>>> saved;
};

} // namespace

TEST(NoArgumentsTest, without_arguments_the_program_runs)
{
    const Capture out;
    const Capture err;
    EXPECT_FALSE(
            no_arguments({}, "tiny-x", "About x.\n", out.get(), err.get()));
    EXPECT_EQ(out.text(), "");
    EXPECT_EQ(err.text(), "");
}

TEST(NoArgumentsTest, help_is_written_to_the_output_and_succeeds)
{
    const Capture out;
    const Capture err;
    EXPECT_EQ(no_arguments({"--help"}, "tiny-x", "About x.\n", out.get(),
                           err.get()),
              0);
    EXPECT_EQ(out.text(),
              "usage: tiny-x\nAbout x.\nDocumentation: "
              "https://ondratu.github.io/tiny-shell/applications.html\n");
    EXPECT_EQ(err.text(), "");
}

TEST(NoArgumentsTest, another_argument_is_an_error_with_the_same_text)
{
    const Capture out;
    const Capture err;
    EXPECT_EQ(no_arguments({"--bad"}, "tiny-x", "About x.\n", out.get(),
                           err.get()),
              2);
    EXPECT_EQ(out.text(), "");
    EXPECT_EQ(err.text(),
              "usage: tiny-x\nAbout x.\nDocumentation: "
              "https://ondratu.github.io/tiny-shell/applications.html\n");
}

TEST(ArgumentsOfTest, the_name_of_the_program_is_left_out)
{
    char program[] = "tiny-x";
    char first[] = "--a";
    char second[] = "b";
    char* argv[] = {program, first, second};
    EXPECT_EQ(arguments_of(3, argv), (Strings{"--a", "b"}));
    EXPECT_EQ(arguments_of(1, argv), Strings{});
}

TEST_F(ConfigEnvironmentTest, the_files_of_the_user_are_read_and_listed)
{
    write(root / "home/tiny-shell.ini", "[display]\nscale = 1.5\n");
    const Capture err;
    Strings files;
    const auto config = load_user_config("tiny-x", err.get(), &files);
    EXPECT_DOUBLE_EQ(config.scale, 1.5);
    EXPECT_EQ(err.text(), "");
    ASSERT_FALSE(files.empty());
    EXPECT_EQ(files.back(), (root / "home/tiny-shell.ini").string());
}

TEST_F(ConfigEnvironmentTest, a_problem_in_a_file_is_reported_with_the_program)
{
    write(root / "home/tiny-shell.ini", "[display]\nscale = banana\n");
    const Capture err;
    load_user_config("tiny-x", err.get());
    EXPECT_NE(err.text().find("tiny-x: "), std::string::npos) << err.text();
}
