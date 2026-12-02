#include <gtest/gtest.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "wm/power.h"

using tiny::wm::command_problem;
using tiny::wm::default_power_commands;
using tiny::wm::System;
using tiny::wm::system_power_commands;

namespace {

//! A root directory with the files that tell what Linux can do
struct FakeRoot {
    FakeRoot():
        path(std::filesystem::temp_directory_path() /
             ("tiny-power-" + std::to_string(getpid())))
    {
        std::filesystem::remove_all(path);
        std::filesystem::create_directories(path / "sys/power");
    }
    ~FakeRoot() { std::filesystem::remove_all(path); }

    void systemd() const
    {
        std::filesystem::create_directories(path / "run/systemd/system");
    }

    void states(const std::string& text) const
    {
        std::ofstream(path / "sys/power/state") << text;
    }

    std::filesystem::path path;
};

} // namespace

TEST(PowerTest, linux_uses_systemd)
{
    const auto c = default_power_commands(System::Linux);
    EXPECT_EQ(c.reboot, "systemctl reboot");
    EXPECT_EQ(c.poweroff, "systemctl poweroff");
    EXPECT_EQ(c.suspend, "systemctl suspend");
    EXPECT_EQ(c.hibernate, "systemctl hibernate");
    EXPECT_EQ(default_power_commands(System::Other).reboot, c.reboot);
}

TEST(PowerTest, the_bsd_systems_shut_down_without_systemd)
{
    for (const System system : {System::FreeBsd, System::OpenBsd,
                                System::NetBsd, System::DragonFly}) {
        const auto c = default_power_commands(system);
        EXPECT_EQ(c.reboot, "/sbin/shutdown -r now");
        EXPECT_EQ(c.poweroff, "/sbin/shutdown -p now");
    }
}

TEST(PowerTest, each_bsd_sleeps_its_own_way)
{
    EXPECT_EQ(default_power_commands(System::FreeBsd).suspend, "/usr/sbin/zzz");
    EXPECT_EQ(default_power_commands(System::FreeBsd).hibernate, "");
    EXPECT_EQ(default_power_commands(System::OpenBsd).suspend, "/usr/sbin/zzz");
    EXPECT_EQ(default_power_commands(System::OpenBsd).hibernate,
              "/usr/sbin/ZZZ");
    for (const System system : {System::NetBsd, System::DragonFly}) {
        EXPECT_EQ(default_power_commands(system).suspend, "");
        EXPECT_EQ(default_power_commands(system).hibernate, "");
    }
}

TEST(PowerTest, linux_offers_the_states_of_the_kernel)
{
    const FakeRoot root;
    root.systemd();
    root.states("freeze mem disk\n");
    auto c = system_power_commands(System::Linux, root.path);
    EXPECT_EQ(c.suspend, "systemctl suspend");
    EXPECT_EQ(c.hibernate, "systemctl hibernate");

    root.states("freeze\n");
    c = system_power_commands(System::Linux, root.path);
    EXPECT_EQ(c.suspend, "systemctl suspend");
    EXPECT_EQ(c.hibernate, "");

    root.states("\n");
    c = system_power_commands(System::Linux, root.path);
    EXPECT_EQ(c.suspend, "");
}

TEST(PowerTest, linux_without_systemd_has_no_command_to_sleep)
{
    const FakeRoot root;
    root.states("freeze mem disk\n");
    const auto c = system_power_commands(System::Linux, root.path);
    EXPECT_EQ(c.suspend, "");
    EXPECT_EQ(c.hibernate, "");
    EXPECT_EQ(c.reboot, "systemctl reboot"); // as before
}

TEST(PowerTest, the_other_systems_are_not_looked_at)
{
    const FakeRoot root;
    EXPECT_EQ(system_power_commands(System::FreeBsd, root.path).suspend,
              "/usr/sbin/zzz");
}

TEST(PowerTest, a_command_with_a_path_that_can_not_be_run_is_a_problem)
{
    EXPECT_NE(command_problem("/nonexistent/shutdown -r now"), "");
    EXPECT_NE(command_problem("  /etc/passwd"), "");
    EXPECT_NE(command_problem("/tmp"), ""); // a directory
    EXPECT_EQ(command_problem("/bin/sh -c true"), "");
    // searched in PATH or read by the shell: not looked at
    EXPECT_EQ(command_problem("doas reboot"), "");
    EXPECT_EQ(command_problem("\"/opt/my programs/off\""), "");
    EXPECT_EQ(command_problem("/opt/off;true"), "");
    EXPECT_EQ(command_problem("/opt/off-[0-9]/off"), "");
    EXPECT_EQ(command_problem(""), "");
}

TEST(PowerTest, each_action_has_its_method_of_logind)
{
    using tiny::wm::power_method;
    using tiny::wm::PowerAction;
    EXPECT_STREQ(power_method(PowerAction::Reboot), "Reboot");
    EXPECT_STREQ(power_method(PowerAction::PowerOff), "PowerOff");
    EXPECT_STREQ(power_method(PowerAction::Suspend), "Suspend");
    EXPECT_STREQ(power_method(PowerAction::Hibernate), "Hibernate");
}
