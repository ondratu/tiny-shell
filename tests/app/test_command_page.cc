#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "app/command_page.h"

using tiny::app::SettingsForm;
using Values = SettingsForm::Values;

namespace {

Values of_text(const std::string& text)
{
    return tiny::app::with_commands({}, tiny::wm::parse_config({{"t", text}}));
}

//! The changes as "key=value", "-key" for one that is taken out
std::vector<std::string> changes(const Values& before, const Values& after)
{
    std::vector<std::string> rv;
    for (const auto& c : tiny::app::command_changes(before, after)) {
        EXPECT_EQ(c.section, "commands");
        rv.push_back(c.remove ? "-" + c.key : c.key + "=" + c.value);
    }
    return rv;
}

using Strings = std::vector<std::string>;

} // namespace

TEST(CommandPageTest, without_keys_everything_is_automatic)
{
    const Values v = of_text("");

    EXPECT_EQ(v.lock_command, "");
    EXPECT_EQ(v.reboot_command, "");
    EXPECT_EQ(v.poweroff_command, "");
    EXPECT_EQ(v.suspend_item, "");
    EXPECT_EQ(v.suspend_command, "");
    EXPECT_EQ(v.hibernate_item, "");
    EXPECT_EQ(v.hibernate_command, "");
}

TEST(CommandPageTest, the_commands_that_are_written_show)
{
    const Values v =
            of_text("[commands]\nlock = slock\nreboot = r\npoweroff = p\n"
                    "suspend = s\nhibernate =\n");

    EXPECT_EQ(v.lock_command, "slock");
    EXPECT_EQ(v.reboot_command, "r");
    EXPECT_EQ(v.poweroff_command, "p");
    EXPECT_EQ(v.suspend_item, "");
    EXPECT_EQ(v.suspend_command, "s");
    EXPECT_EQ(v.hibernate_item, "off");
    EXPECT_EQ(v.hibernate_command, "");
}

TEST(CommandPageTest, a_default_that_is_written_is_a_choice_of_the_user)
{
    const tiny::wm::Config defaults;
    const Values v = of_text("[commands]\nlock = tiny-lock\nreboot = " +
                             defaults.reboot_command + "\n");

    EXPECT_EQ(v.lock_command, "tiny-lock");
    EXPECT_EQ(v.reboot_command, defaults.reboot_command);
    EXPECT_EQ(v.poweroff_command, "");
}

TEST(CommandPageTest, a_command_of_a_lower_file_stays_under_an_empty_one)
{
    const Values v = tiny::app::with_commands(
            {}, tiny::wm::parse_config({{"global", "[commands]\nlock = x\n"},
                                        {"user", "[commands]\nlock =\n"}}));

    EXPECT_EQ(v.lock_command, "x");
}

TEST(CommandPageTest, nothing_changed_writes_nothing)
{
    const Values v = of_text("[commands]\nreboot = r\nsuspend =\n");

    EXPECT_EQ(changes(v, v), Strings{});
}

TEST(CommandPageTest, a_new_command_is_written)
{
    Values after;
    after.lock_command = " slock ";
    after.reboot_command = "r";
    after.poweroff_command = "p";
    after.suspend_command = "s";
    after.hibernate_command = "h";

    EXPECT_EQ(changes({}, after),
              (Strings{"lock=slock", "reboot=r", "poweroff=p", "suspend=s",
                       "hibernate=h"}));
}

TEST(CommandPageTest, a_command_that_is_cleared_is_taken_out)
{
    const Values before = of_text(
            "[commands]\nlock = a\nreboot = b\npoweroff = c\nsuspend = d\n"
            "hibernate =\n");

    EXPECT_EQ(changes(before, {}), (Strings{"-lock", "-reboot", "-poweroff",
                                            "-suspend", "-hibernate"}));
}

TEST(CommandPageTest, a_hidden_item_is_an_empty_command)
{
    Values hidden;
    hidden.suspend_item = "off";
    hidden.suspend_command = "ignored";

    EXPECT_EQ(changes({}, hidden), Strings{"suspend="});

    Values still_hidden = hidden;
    still_hidden.suspend_command = "else";
    EXPECT_EQ(changes(hidden, still_hidden), Strings{});
}

TEST(CommandPageTest, the_page_gives_back_the_values_it_was_made_of)
{
    Values v;
    v.lock_command = "a";
    v.reboot_command = "b";
    v.poweroff_command = "c";
    v.suspend_item = "off";
    v.suspend_command = "d";
    v.hibernate_item = "";
    v.hibernate_command = "e";

    const SettingsForm::PluginRow page = tiny::app::command_page(v);
    ASSERT_EQ(page.specs.size(), page.values.size());
    for (size_t i = 0; i < page.specs.size(); ++i) {
        EXPECT_TRUE(tiny::plugin::valid_setting_value(page.specs[i],
                                                      page.values[i]));
        EXPECT_FALSE(page.specs[i].note.empty());
    }
    Values read;
    tiny::app::read_command_page(page, read);
    EXPECT_EQ(changes(v, read), Strings{});
    EXPECT_EQ(read.suspend_command, "d");
}
