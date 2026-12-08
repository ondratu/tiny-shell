#include "host_fixture.h"

#include <filesystem>

#ifdef TINY_HAVE_LUA

// The theme plugin: the model (the icon of a style, the style that a click
// changes to) is tested in a script that replaces plugin.lua, the plugin
// itself by a click on its button in a panel whose services change a style.

namespace {

namespace fs = std::filesystem;

class ThemePluginTest : public HostTest {
  protected:
    void SetUp() override
    {
        source = "data/tiny-shell/plugins/theme";
        if (!fs::exists(source)) {
            GTEST_SKIP() << "run from the directory of the sources";
        }
    }

    //! Puts the files of the plugin into the tree; `plugin.lua` is the plugin's
    //! own unless `script` is given
    void install(const std::string& script = "")
    {
        const fs::path dir = tree.path / "theme";
        tree.add("theme", script);
        for (const auto& entry : fs::directory_iterator(source)) {
            if (script.empty() || entry.path().filename() != "plugin.lua") {
                fs::copy_file(entry.path(), dir / entry.path().filename(),
                              fs::copy_options::overwrite_existing);
            }
        }
        config.plugins["theme"].enabled = true; // the file says no
    }

    fs::path source;
};

void click(Window window)
{
    XEvent release = make_event(ButtonRelease);
    release.xbutton.button = Button1;
    send(window, make_event(EnterNotify));
    send(window, release);
}

} // namespace

TEST_F(ThemePluginTest, the_moon_is_the_dark_style_and_the_sun_the_light_one)
{
    install(R"LUA(
local model = require("model")
local function eq(got, want, what)
    if got ~= want then
        tiny.log("FAIL " .. what .. ": got " .. tostring(got) .. ", want " .. tostring(want))
    end
end
eq(model.icon("dark"), "weather-clear-night", "dark")
eq(model.icon("light"), "weather-clear", "light")
eq(model.icon("other"), "weather-clear-night", "a style that is not known")
eq(model.icon("auto"), "theme-auto", "auto")
eq(model.other("dark", true), "light", "dark with auto")
eq(model.other("light", true), "auto", "light with auto")
eq(model.other("auto", true), "dark", "auto with auto")
eq(model.other("auto"), "light", "auto without it")
eq(model.other("dark"), "light", "a click in the dark style")
eq(model.other("light"), "dark", "a click in the light style")
eq(model.other("other"), "light", "a click in a style that is not known")
tiny.log("DONE")
)LUA");
    PluginHost host(services);
    host.apply(tree.find(), config);
    EXPECT_TRUE(logged("plugin theme: DONE"));
    for (const std::string& line : lines) {
        EXPECT_EQ(line.find("FAIL"), std::string::npos) << line;
    }
    EXPECT_EQ(host.error_of("theme"), "");
}

TEST_F(ThemePluginTest, the_icons_of_the_model_are_in_the_set_of_the_shell)
{
    for (const char* name :
         {"weather-clear-night", "weather-clear", "theme-auto"}) {
        for (const char* color : {"white", "black"}) {
            EXPECT_TRUE(fs::exists(fs::path("data/tiny-shell/icons") / color /
                                   (std::string(name) + "-symbolic.svg")))
                    << color << "/" << name;
        }
    }
}

TEST_F(ThemePluginTest,
       a_click_changes_the_style_and_the_next_one_changes_it_back)
{
    install();
    std::vector<std::string> asked;
    services.set_theme = [&](const std::string& style) {
        asked.push_back(style);
        theme = style;
    };
    const auto before = children_of(panel.get_window());
    PluginHost host(services);
    host.apply(tree.find(), config);
    ASSERT_EQ(host.running(), std::vector<std::string>{"theme"});
    EXPECT_EQ(host.error_of("theme"), "");
    const auto after = children_of(panel.get_window());
    ASSERT_EQ(after.size(), before.size() + 1);
    click(after.back());
    click(after.back());
    click(after.back());
    EXPECT_EQ(asked, (std::vector<std::string>{"light", "dark", "light"}));
    EXPECT_EQ(theme, "light");
    EXPECT_EQ(host.error_of("theme"), "");
}

TEST_F(ThemePluginTest, the_click_goes_through_the_automatic_mode_when_asked_to)
{
    install();
    config.plugins["theme"].values["auto"] = "yes";
    std::vector<std::string> asked;
    services.theme_mode = [&] { return theme; };
    services.set_theme = [&](const std::string& style) {
        asked.push_back(style);
        theme = style; // "auto" is a mode that the fake shell shows as such
    };
    const auto before = children_of(panel.get_window());
    PluginHost host(services);
    host.apply(tree.find(), config);
    const auto after = children_of(panel.get_window());
    ASSERT_EQ(after.size(), before.size() + 1);
    for (int i = 0; i < 4; ++i) {
        click(after.back());
    }
    EXPECT_EQ(asked,
              (std::vector<std::string>{"light", "auto", "dark", "light"}));
    EXPECT_EQ(host.error_of("theme"), "");
}

TEST_F(ThemePluginTest, a_style_changed_elsewhere_is_followed)
{
    // the plugin shows the style of the shell, so a click after the style
    // changed in tiny-settings changes it back, not to the same one again
    install();
    std::vector<std::string> asked;
    services.set_theme = [&](const std::string& style) {
        asked.push_back(style);
        theme = style;
    };
    PluginHost host(services);
    host.apply(tree.find(), config);
    const auto after = children_of(panel.get_window());
    theme = "light";
    config.raw[{"theme", "style"}] = "light";
    host.apply(tree.find(), config); // told with on_config, not started again
    click(after.back());
    EXPECT_EQ(asked, std::vector<std::string>{"dark"});
    EXPECT_EQ(host.error_of("theme"), "");
}

#endif // TINY_HAVE_LUA
