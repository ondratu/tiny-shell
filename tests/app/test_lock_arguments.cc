#include <gtest/gtest.h>

#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "app/lock_arguments.h"

using tiny::app::lock_auth_command;
using tiny::app::lock_options_of;
using tiny::app::LockAction;
using tiny::app::parse_lock_arguments;
using Strings = std::vector<std::string>;

TEST(ParseLockArgumentsTest, no_argument_locks)
{
    EXPECT_EQ(parse_lock_arguments({}), LockAction::Lock);
}

TEST(ParseLockArgumentsTest, probe_only_checks)
{
    EXPECT_EQ(parse_lock_arguments({"--probe"}), LockAction::Probe);
}

TEST(ParseLockArgumentsTest, help_and_a_wrong_argument_stop_the_lock)
{
    EXPECT_EQ(parse_lock_arguments({"--help"}), LockAction::Help);
    EXPECT_EQ(parse_lock_arguments({"--probe", "--help"}), LockAction::Help);
    EXPECT_EQ(parse_lock_arguments({"--bogus"}), LockAction::Error);
    EXPECT_EQ(parse_lock_arguments({"--probe", "--bogus"}), LockAction::Error);
}

namespace {

//! A directory with the programs of the lock
class LockAuthCommandTest : public ::testing::Test {
  protected:
    void SetUp() override
    {
        dir = std::filesystem::temp_directory_path() /
              ("tiny-lock-args" + std::to_string(getpid()));
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        for (const char* name : {"tiny-lock", "tiny-lock-auth"}) {
            std::ofstream(dir / name) << "#!/bin/sh\n";
            chmod((dir / name).c_str(), 0755);
        }
        program = (dir / "tiny-lock").string();
    }

    void TearDown() override { std::filesystem::remove_all(dir); }

    std::filesystem::path dir;
    std::string program;
};

} // namespace

TEST_F(LockAuthCommandTest, it_names_the_program_next_to_the_lock_and_the_way)
{
    tiny::wm::Config config;
    config.lock_auth = "pam";
    config.lock_pam_service = "svc";
    EXPECT_EQ(
            lock_auth_command(program, config),
            (Strings{
                    std::filesystem::canonical(dir / "tiny-lock-auth").string(),
                    "--method", "pam", "--service", "svc"}));
}

TEST(LockAuthCommandNameTest, without_it_next_to_the_lock_the_name_is_searched)
{
    EXPECT_EQ(
            lock_auth_command("/nowhere/tiny-lock", tiny::wm::Config{}).front(),
            "tiny-lock-auth");
}

TEST_F(LockAuthCommandTest, the_checker_and_pwcheck_are_given_when_they_are_set)
{
    tiny::wm::Config config;
    config.lock_checker = "/sbin/chk";
    config.lock_pwcheck = "/x/pw";
    const Strings command = lock_auth_command(program, config);
    ASSERT_EQ(command.size(), 9u);
    EXPECT_EQ(Strings(command.begin() + 5, command.end()),
              (Strings{"--checker", "/sbin/chk", "--pwcheck", "/x/pw"}));
}

TEST(LockOptionsTest, the_date_is_the_clock_without_the_time)
{
    tiny::wm::Config config;
    config.clock_format = "%A %e %B %R";
    EXPECT_EQ(lock_options_of(config).date_format, "%A %e %B");
}

TEST(LockOptionsTest, the_lock_goes_black_when_the_display_would_go_off)
{
    tiny::wm::Config config;
    config.display_off_minutes = 5;
    const auto options = lock_options_of(config);
    EXPECT_EQ(options.blank_after, std::chrono::minutes(5));
    EXPECT_TRUE(options.from_last_input);
}

TEST(LockOptionsTest, it_does_not_blank_when_the_display_is_not_set_to_go_off)
{
    for (const int minutes : {-1, 0}) {
        tiny::wm::Config config;
        config.display_off_minutes = minutes;
        const auto options = lock_options_of(config);
        EXPECT_EQ(options.blank_after.count(), 0) << minutes;
        EXPECT_FALSE(options.from_last_input) << minutes;
    }
}
