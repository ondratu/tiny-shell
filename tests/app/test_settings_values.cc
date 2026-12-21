#include <gtest/gtest.h>

#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "app/settings_values.h"
#include "wm/dock_mode.h"

namespace fs = std::filesystem;
using tiny::app::KeyboardChoice;
using tiny::app::settings_changes;
using tiny::app::settings_values;
using tiny::app::SettingsForm;
using tiny::wm::Config;
using tiny::wm::IniValue;
using Values = SettingsForm::Values;
using Strings = std::vector<std::string>;

namespace {

const Strings no_dirs = {};

Values values_of(const Config& config)
{
    return settings_values(config, {}, {}, no_dirs);
}

//! The changes of `after` against `before`, as "section.key=value"
Strings written(const Values& before, const Values& after,
                const KeyboardChoice& keyboard = {})
{
    Strings rv;
    for (const IniValue& change :
         settings_changes(before, after, keyboard).values) {
        rv.push_back(change.section + "." + change.key + "=" + change.value);
    }
    return rv;
}

} // namespace

TEST(SettingsValuesTest, the_text_of_the_configuration_is_in_the_form)
{
    Config config;
    config.font = "Cantarell";
    config.terminal_line = "kitty";
    config.scale = 1.5;
    config.font_size = 11;
    config.font_style = "Bold";
    config.xft_antialias = "1";
    config.xft_hinting = "0";
    config.xft_rgba = "rgb";
    config.wallpaper_set = true;
    config.wallpaper_file = "/a.png";
    config.wallpaper_mode = "tile";
    config.clock_format = "%R";
    config.hot_corner = "show-desktop";
    config.cursor_theme = "Adwaita";

    const Values v = values_of(config);

    EXPECT_EQ(v.font, "Cantarell");
    EXPECT_EQ(v.terminal, "kitty");
    EXPECT_EQ(v.scale, "1.5");
    EXPECT_EQ(v.size, "11");
    EXPECT_EQ(v.style, "Bold");
    EXPECT_EQ(v.antialias, "1");
    EXPECT_EQ(v.hinting, "0");
    EXPECT_EQ(v.rgba, "rgb");
    EXPECT_EQ(v.wallpaper, "/a.png");
    EXPECT_EQ(v.wallpaper_mode, "tile");
    EXPECT_EQ(v.clock_format, "%R");
    EXPECT_EQ(v.hot_corner, "show-desktop");
    EXPECT_EQ(v.cursor_theme, "Adwaita");
}

TEST(SettingsValuesTest, the_default_wallpaper_is_found_in_the_data_directories)
{
    const fs::path root = fs::temp_directory_path() /
                          ("tiny-values" + std::to_string(getpid()));
    fs::remove_all(root);
    fs::create_directories(root / "backgrounds/tiny-shell");
    std::ofstream(root /
                  "backgrounds/tiny-shell/tiny-shell-hazel-night-1920x1080.jpg")
            << "x";

    const Values v = settings_values(Config{}, {}, {}, {root.string()});

    EXPECT_EQ(v.wallpaper,
              (root /
               "backgrounds/tiny-shell/tiny-shell-hazel-night-1920x1080.jpg")
                      .string());
    fs::remove_all(root);
}

TEST(SettingsValuesTest,
     the_first_choice_of_a_field_is_the_default_of_the_shell)
{
    const Values v = values_of(Config{});

    EXPECT_EQ(v.dock, "");        // auto-hide
    EXPECT_EQ(v.theme, "");       // dark
    EXPECT_EQ(v.panel_style, ""); // auto
    EXPECT_EQ(v.dock_bar, "");    // full
    EXPECT_EQ(v.dock_click, "");  // minimize
    EXPECT_EQ(v.dock_desktop, "no");
    EXPECT_EQ(v.clock_position, ""); // center
    EXPECT_EQ(v.week_start, "");     // Monday
    EXPECT_EQ(v.notifications, "");  // auto
    EXPECT_EQ(v.monitor_placement, "");
    EXPECT_EQ(v.lock_delay, "");
    EXPECT_EQ(v.cursor_size, "");
}

TEST(SettingsValuesTest, a_choice_that_is_not_the_default_is_named)
{
    Config config;
    config.dock_mode = tiny::wm::DockMode::On;
    config.style = tiny::Variant::Light;
    config.panel_style = tiny::Look::Dark;
    config.dock_bar = tiny::wm::DockBar::Half;
    config.dock_click = tiny::wm::DockClick::Focus;
    config.dock_show_desktop = true;
    config.clock_position = tiny::wm::ClockPosition::Left;
    config.week_start = tiny::wm::WeekStart::Sunday;
    config.notification_count = tiny::wm::NotificationCount::Shown;
    config.monitor_placement = tiny::wm::Placement::Left;
    config.lock_delay_minutes = 5;
    config.cursor_size = 32;

    const Values v = values_of(config);

    EXPECT_EQ(v.dock, tiny::wm::dock_mode_name(tiny::wm::DockMode::On));
    EXPECT_EQ(v.theme, "light");
    EXPECT_EQ(v.panel_style, "dark");
    EXPECT_EQ(v.dock_bar, "half");
    EXPECT_EQ(v.dock_click, "focus");
    EXPECT_EQ(v.dock_desktop, "yes");
    EXPECT_EQ(v.clock_position, "left");
    EXPECT_EQ(v.week_start, "sunday");
    EXPECT_EQ(v.notifications, "always");
    EXPECT_EQ(v.monitor_placement,
              tiny::wm::placement_name(tiny::wm::Placement::Left));
    EXPECT_EQ(v.lock_delay, "5");
    EXPECT_EQ(v.cursor_size, "32");
}

TEST(SettingsValuesTest, the_other_names_of_the_choices)
{
    Config config;
    config.style_auto = true;
    config.clock_position = tiny::wm::ClockPosition::Right;
    config.notification_count = tiny::wm::NotificationCount::Hidden;
    EXPECT_EQ(values_of(config).theme, "auto");
    EXPECT_EQ(values_of(config).clock_position, "right");
    EXPECT_EQ(values_of(config).notifications, "never");
}

TEST(SettingsValuesTest, the_time_to_switch_the_display_off)
{
    Config config;
    config.display_off_minutes = -1;
    EXPECT_EQ(values_of(config).display_off, "");
    config.display_off_minutes = 0;
    EXPECT_EQ(values_of(config).display_off, "never");
    config.display_off_minutes = 15;
    EXPECT_EQ(values_of(config).display_off, "15");
}

TEST(SettingsValuesTest, the_gtk_themes_are_the_names_of_the_config)
{
    EXPECT_EQ(values_of(Config{}).gtk_theme, "Adwaita");
    EXPECT_EQ(values_of(Config{}).gtk_theme_dark, "Adwaita-dark");

    Config config;
    config.gtk_theme = "adw-gtk3";
    config.gtk_theme_dark = "adw-gtk3-dark";

    EXPECT_EQ(values_of(config).gtk_theme, "adw-gtk3");
    EXPECT_EQ(values_of(config).gtk_theme_dark, "adw-gtk3-dark");
}

TEST(SettingsChangesTest, the_gtk_themes_are_written_and_followed_at_once)
{
    const Values before = values_of(Config{});
    Values after = before;
    after.gtk_theme = "adw-gtk3";
    after.gtk_theme_dark = "adw-gtk3-dark";

    EXPECT_EQ(written(before, after),
              (Strings{"theme.gtk_theme=adw-gtk3",
                       "theme.gtk_theme_dark=adw-gtk3-dark"}));
    EXPECT_TRUE(settings_changes(before, after, {}).switches);
}

TEST(SettingsValuesTest, the_switches_are_yes_or_no)
{
    Config config;
    config.system_tray = false;
    config.applications_menu = false;
    config.lock_before_sleep = false;
    config.xsettings = false;
    config.session_autostart = false;
    config.session_confirm = true;
    config.keyboard_indicator = true;
    config.display_dpms = false;

    const Values v = values_of(config);

    EXPECT_EQ(v.system_tray, "no");
    EXPECT_EQ(v.applications_menu, "no");
    EXPECT_EQ(v.lock_before_sleep, "no");
    EXPECT_EQ(v.xsettings, "no");
    EXPECT_EQ(v.session_autostart, "no");
    EXPECT_EQ(v.session_confirm, "yes");
    EXPECT_EQ(v.keyboard_indicator, "yes");
    EXPECT_EQ(v.display_dpms, "no");
}

TEST(SettingsValuesTest, the_switch_of_the_layouts_is_read_from_the_options)
{
    const Values v = settings_values(
            Config{}, {}, {"us", "", "ctrl:nocaps,grp:alt_shift_toggle"},
            no_dirs);

    EXPECT_EQ(v.keyboard_switch, "grp:alt_shift_toggle");
}

TEST(SettingsValuesTest, the_commands_of_the_configuration_are_in_the_form)
{
    Config config;
    config.lock_command = "slock";

    EXPECT_EQ(values_of(config).lock_command, "slock");
}

TEST(KeyboardOfConfigTest, the_settings_have_a_keyboard_when_they_name_a_layout)
{
    Config config;
    EXPECT_FALSE(tiny::app::keyboard_of_config(config));

    config.keyboard_layout = "cz";
    config.keyboard_variant = "qwerty";
    config.keyboard_options = "ctrl:nocaps";
    const auto names = tiny::app::keyboard_of_config(config);
    if (!names) {
        FAIL() << "no keyboard";
    }
    EXPECT_EQ(names->layout, "cz");
    EXPECT_EQ(names->variant, "qwerty");
    EXPECT_EQ(names->options, "ctrl:nocaps");
}

TEST(SettingsChangesTest, nothing_changed_writes_nothing)
{
    const Values v = values_of(Config{});

    const auto changes = settings_changes(v, v, {});

    EXPECT_TRUE(changes.values.empty());
    EXPECT_FALSE(changes.wallpaper);
    EXPECT_FALSE(changes.keyboard);
    EXPECT_FALSE(changes.cursor);
    EXPECT_FALSE(changes.switches);
}

TEST(SettingsChangesTest, a_text_is_written_as_it_is)
{
    const Values before = values_of(Config{});
    Values after = before;
    after.font = "Mono";
    after.scale = "2";
    after.size = "14";
    after.style = "Bold";
    after.terminal = "kitty";
    after.clock_format = "%H";
    after.light_from = "06:00";
    after.light_to = "20:00";
    after.display_off = "10";
    after.display_dpms = "no";
    after.session_autostart = "no";
    after.session_confirm = "yes";
    after.system_tray = "no";
    after.applications_menu = "no";
    after.lock_before_sleep = "no";
    after.xsettings = "no";
    after.cursor_theme = "Adwaita";

    EXPECT_EQ(
            written(before, after),
            (Strings{"theme.font=Mono", "display.scale=2", "theme.font_size=14",
                     "theme.font_style=Bold", "commands.terminal=kitty",
                     "panel.clock_format=%H", "theme.light_from=06:00",
                     "theme.light_to=20:00", "display.off_after=10",
                     "display.dpms=no", "session.autostart=no",
                     "session.confirm=yes", "theme.cursor_theme=Adwaita",
                     "panel.system_tray=no", "panel.applications_menu=no",
                     "lock.before_sleep=no", "theme.xsettings=no"}));
}

TEST(SettingsChangesTest, the_first_choice_is_written_with_its_name)
{
    Values before = values_of(Config{});
    before.clock_position = "left";
    before.week_start = "sunday";
    before.notifications = "never";
    before.dock = "on";
    before.theme = "light";
    before.panel_style = "dark";
    before.dock_style = "dark";
    before.dock_bar = "half";
    before.dock_click = "focus";
    before.launcher_style = "dark";
    before.lock_style = "dark";
    before.lock_delay = "5";
    before.cursor_size = "32";
    before.primary_monitor = "1";
    before.secondary_monitor = "2";
    before.monitor_placement = "cascade";
    before.hot_corner = "show-desktop";
    Values after = before;
    after.clock_position = after.week_start = after.notifications = "";
    after.dock = after.theme = after.panel_style = after.dock_style = "";
    after.dock_bar = after.launcher_style = after.lock_style = "";
    after.dock_click = "";
    after.lock_delay = after.cursor_size = after.primary_monitor = "";
    after.secondary_monitor = after.monitor_placement = after.hot_corner = "";

    EXPECT_EQ(
            written(before, after),
            (Strings{"panel.clock_position=center", "panel.week_start=monday",
                     "panel.notifications=auto", "dock.mode=autohide",
                     "theme.style=dark", "panel.style=auto", "dock.style=auto",
                     "dock.bar=full", "dock.click_active=minimize",
                     "launcher.style=auto", "lock.style=auto",
                     "lock.delay=never", "theme.cursor_size=0",
                     "monitors.primary=auto", "monitors.secondary=auto",
                     "monitors.placement=keep", "desktop.hot_corner=off"}));
}

TEST(SettingsChangesTest, the_icon_of_the_desktop_is_written_as_yes_or_no)
{
    const Values off = values_of(Config{});
    Values on = off;
    on.dock_desktop = "yes";

    EXPECT_EQ(written(off, on), (Strings{"dock.show_desktop=yes"}));
    EXPECT_EQ(written(on, off), (Strings{"dock.show_desktop=no"}));
}

TEST(SettingsChangesTest, the_options_of_xft_are_written_when_they_change)
{
    const Values before = values_of(Config{});
    Values after = before;
    after.antialias = "1";
    after.rgba = "bgr";

    EXPECT_EQ(written(before, after),
              (Strings{"xft.antialias=1", "xft.rgba=bgr"}));
}

TEST(SettingsChangesTest, the_wallpaper_says_it_changed_and_what)
{
    const Values before = values_of(Config{});
    Values after = before;
    after.wallpaper = "/b.png";

    auto changes = settings_changes(before, after, {});
    EXPECT_TRUE(changes.wallpaper);
    EXPECT_EQ(written(before, after), (Strings{"wallpaper.file=/b.png"}));

    after = before;
    after.wallpaper_mode = "center";
    changes = settings_changes(before, after, {});
    EXPECT_TRUE(changes.wallpaper);
    EXPECT_EQ(written(before, after), (Strings{"wallpaper.mode=center"}));
}

TEST(SettingsChangesTest, a_wallpaper_that_is_removed_is_written_empty)
{
    Values before = values_of(Config{});
    before.wallpaper = "/a.png";
    Values after = before;
    after.wallpaper = "";

    EXPECT_EQ(written(before, after), (Strings{"wallpaper.file="}));
}

TEST(SettingsChangesTest,
     a_change_of_the_layouts_writes_the_keyboard_and_the_switch)
{
    const Values before = values_of(Config{});
    Values after = before;
    after.keyboard_switch = "grp:alt_shift_toggle";
    const KeyboardChoice keyboard = {"us,cz", ",qwerty", "us", "",
                                     "ctrl:nocaps"};

    const auto changes = settings_changes(before, after, keyboard);

    EXPECT_TRUE(changes.keyboard);
    EXPECT_EQ(written(before, after, keyboard),
              (Strings{"keyboard.layout=us,cz", "keyboard.variant=,qwerty",
                       "keyboard.options=ctrl:nocaps,grp:alt_shift_toggle"}));
}

TEST(SettingsChangesTest, other_layouts_are_a_change_without_a_new_switch)
{
    const Values v = values_of(Config{});

    const auto changes = settings_changes(v, v, {"cz", "", "us", "", ""});

    EXPECT_TRUE(changes.keyboard);
    EXPECT_EQ(changes.values.size(), 3u);
}

TEST(SettingsChangesTest, the_indicator_alone_does_not_write_the_layouts)
{
    const Values before = values_of(Config{});
    Values after = before;
    after.keyboard_indicator = "yes";
    const KeyboardChoice same = {"us", "", "us", "", ""};

    const auto changes = settings_changes(before, after, same);

    EXPECT_TRUE(changes.keyboard);
    EXPECT_EQ(written(before, after, same),
              (Strings{"keyboard.indicator=yes"}));
}

TEST(SettingsChangesTest, the_cursor_is_a_change_of_its_theme_or_size)
{
    const Values before = values_of(Config{});
    Values after = before;
    after.cursor_size = "48";
    EXPECT_TRUE(settings_changes(before, after, {}).cursor);
    after = before;
    after.cursor_theme = "Adwaita";
    EXPECT_TRUE(settings_changes(before, after, {}).cursor);
}

TEST(SettingsChangesTest, the_switches_are_what_the_shell_follows_while_it_runs)
{
    const Values before = values_of(Config{});
    for (const auto member :
         {&Values::system_tray, &Values::applications_menu,
          &Values::lock_before_sleep, &Values::xsettings, &Values::gtk_theme,
          &Values::gtk_theme_dark, &Values::hot_corner, &Values::clock_format,
          &Values::clock_position, &Values::week_start, &Values::notifications,
          &Values::lock_command}) {
        Values after = before;
        after.*member = before.*member + "x";
        EXPECT_TRUE(settings_changes(before, after, {}).switches);
    }
    Values after = before;
    after.font = "other"; // only after the next login
    EXPECT_FALSE(settings_changes(before, after, {}).switches);
}

TEST(SettingsChangesTest, the_commands_are_written_after_the_rest)
{
    const Values before = values_of(Config{});
    Values after = before;
    after.lock_command = "slock";
    after.font = "Mono";

    const Strings out = written(before, after);

    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(out.front(), "theme.font=Mono");
    EXPECT_EQ(out.back(), "commands.lock=slock");
}

TEST(XftChangesTest, the_value_of_an_option_is_read_by_its_name)
{
    Values v;
    v.antialias = "a";
    v.hinting = "h";
    v.rgba = "r";

    EXPECT_EQ(tiny::app::xft_value(v, tiny::wm::XftOption::Antialias), "a");
    EXPECT_EQ(tiny::app::xft_value(v, tiny::wm::XftOption::Hinting), "h");
    EXPECT_EQ(tiny::app::xft_value(v, tiny::wm::XftOption::Rgba), "r");
}

TEST(XftChangesTest, only_a_changed_option_makes_resources)
{
    const Values before = values_of(Config{});
    EXPECT_TRUE(tiny::app::xft_changes(before, before).empty());

    Values after = before;
    after.hinting = "1";
    EXPECT_EQ(tiny::app::xft_changes(before, after),
              tiny::wm::xft_resources(tiny::wm::XftOption::Hinting, "1"));
}

namespace {

//! A directory of the user and the system with two programs of the autostart
class AutostartValuesTest : public ::testing::Test {
  protected:
    void SetUp() override
    {
        root = fs::temp_directory_path() /
               ("tiny-autostart-values" + std::to_string(getpid()));
        fs::remove_all(root);
        fs::create_directories(root / "user/autostart");
        for (const char* name : {"a.desktop", "b.desktop"}) {
            std::ofstream(root / "user/autostart" / name)
                    << "[Desktop Entry]\nType=Application\nName=" << name
                    << "\nExec=true\n";
        }
        std::ofstream(root / "user/autostart/c.desktop")
                << "[Desktop Entry]\nType=Application\nName=C\nExec=true\n"
                   "TryExec=/no/such/program\n";
    }

    void TearDown() override { fs::remove_all(root); }

    std::string user() const { return (root / "user").string(); }

    std::vector<tiny::xdg::AutostartItem> items() const
    {
        return tiny::xdg::autostart_items({user()}, "", "/usr/bin:/bin");
    }

    fs::path root;
};

} // namespace

TEST_F(AutostartValuesTest, the_list_of_the_form_has_what_each_program_says)
{
    const auto programs = tiny::app::autostart_programs(items());

    ASSERT_EQ(programs.size(), 3u);
    EXPECT_EQ(programs[0].id, "a.desktop");
    EXPECT_EQ(programs[0].name, "a.desktop");
    EXPECT_TRUE(programs[0].enabled);
    EXPECT_FALSE(programs[0].system);
    EXPECT_EQ(programs[0].reason, "");
    EXPECT_EQ(programs[2].id, "c.desktop");
    EXPECT_FALSE(programs[2].enabled); // TryExec is not there
    EXPECT_NE(programs[2].reason, "");
}

TEST_F(AutostartValuesTest, a_program_without_a_name_is_listed_by_its_file)
{
    auto all = items();
    all[0].name.clear();

    EXPECT_EQ(tiny::app::autostart_programs(all)[0].name, "a.desktop");
}

TEST_F(AutostartValuesTest, a_program_that_the_user_switched_is_turned_off)
{
    const auto all = items();
    auto programs = tiny::app::autostart_programs(all);
    programs[1].enabled = false;
    std::string why;

    EXPECT_TRUE(tiny::app::save_autostart(user(), all, programs, why));

    const auto after = items();
    EXPECT_EQ(after[0].state, tiny::xdg::AutostartItem::State::On);
    EXPECT_EQ(after[1].state, tiny::xdg::AutostartItem::State::Off);
}

TEST_F(AutostartValuesTest, programs_that_did_not_change_are_left_alone)
{
    const auto all = items();
    const auto programs = tiny::app::autostart_programs(all);
    std::string why;

    EXPECT_TRUE(tiny::app::save_autostart("/no/such/dir", all, programs, why));
    EXPECT_EQ(why, "");
}

TEST_F(AutostartValuesTest, a_file_that_cant_be_written_says_which)
{
    const auto all = items();
    auto programs = tiny::app::autostart_programs(all);
    programs[0].enabled = false;
    std::ofstream(root / "blocked") << "a file is not a directory";
    std::string why;

    EXPECT_FALSE(tiny::app::save_autostart((root / "blocked").string(), all,
                                           programs, why));
    EXPECT_NE(why.find("can't write a.desktop"), std::string::npos) << why;
}
