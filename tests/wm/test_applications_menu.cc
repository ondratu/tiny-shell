#include "wm_helpers.h"
#include "wm/shell_theme.h"

#include <X11/keysym.h>

#include <algorithm>

#include "wm/applications_menu.h"

namespace {

tiny::xdg::Application app(const std::string& id, const std::string& name,
                           const std::vector<std::string>& categories)
{
    tiny::xdg::Application application;
    application.id = id;
    application.entry.name = name;
    application.entry.categories = categories;
    return application;
}

} // namespace

class ApplicationsMenuTest : public ::testing::Test {
  protected:
    void SetUp() override
    {
        apps = {app("gimp.desktop", "GIMP", {"Graphics"}),
                app("inkscape.desktop", "Inkscape", {"Graphics"}),
                app("firefox.desktop", "Firefox", {"Network"}),
                app("thing.desktop", "Thing", {})};
        menu.list_applications =
                [this]() -> const std::vector<tiny::xdg::Application>& {
            return apps;
        };
        menu.on_launch = [this](const std::string& id) {
            launched.push_back(id);
        };
        menu.realize(root_window());
    }

    void open() { menu.popup(0, 0); }

    //! The name of an application in the shown group
    std::string app_text(size_t place) const
    {
        const auto& group =
                menu.get_groups().at(menu.group_list.get_selected());
        return apps.at(group.apps.at(place)).entry.name;
    }

    XEvent motion(int y) const
    {
        XEvent e = make_event(MotionNotify);
        e.xmotion.y = y;
        return e;
    }

    XEvent button(int type, int y) const
    {
        XEvent e = make_event(type);
        e.xbutton.button = Button1;
        e.xbutton.y = y;
        return e;
    }

    const ShellFonts shell_fonts;
    std::vector<tiny::xdg::Application> apps;
    std::vector<std::string> launched;
    tiny::wm::ApplicationsMenu menu;
    const int row = tiny::wm::shell_theme.popup_item_height;
};

TEST_F(ApplicationsMenuTest, the_groups_are_read_when_it_opens)
{
    EXPECT_TRUE(menu.get_groups().empty());

    open();

    ASSERT_EQ(menu.get_groups().size(), 3u);
    EXPECT_EQ(menu.get_groups()[0].name, "Graphics");
    EXPECT_EQ(menu.get_groups()[1].name, "Internet");
    EXPECT_EQ(menu.get_groups()[2].name, "Other");
    EXPECT_EQ(menu.group_list.get_count(), 3u);
    // the first group is shown
    EXPECT_EQ(menu.group_list.get_selected(), 0u);
    EXPECT_EQ(menu.app_list.get_count(), 2u);
    EXPECT_EQ(app_text(0), "GIMP");
}

TEST_F(ApplicationsMenuTest, the_favorites_are_the_first_group)
{
    menu.list_favorites = [] {
        return std::vector<std::string>{"firefox.desktop"};
    };

    open();

    EXPECT_EQ(menu.get_groups()[0].name, "Favorites");
    EXPECT_EQ(menu.app_list.get_count(), 1u);
    EXPECT_EQ(app_text(0), "Firefox");
}

TEST_F(ApplicationsMenuTest, the_lists_are_side_by_side_with_a_line_between)
{
    open();

    const XWindowAttributes groups = attributes_of(menu.group_list);
    const XWindowAttributes applications = attributes_of(menu.app_list);
    EXPECT_EQ(groups.x, 0);
    EXPECT_EQ(applications.x, groups.width + tiny::wm::shell_theme.dock_line);
    EXPECT_EQ(attributes_of(menu).width,
              groups.width + tiny::wm::shell_theme.dock_line +
                      applications.width);
    EXPECT_GE(applications.width, tiny::wm::shell_theme.menu_width);
    // as high as the biggest of the group count and the largest group
    EXPECT_EQ(groups.height, 3 * row);
    EXPECT_EQ(applications.height, 3 * row);
    EXPECT_EQ(attributes_of(menu).height, 3 * row);
}

TEST_F(ApplicationsMenuTest, the_groups_are_text_only)
{
    open();

    XftFont* font = tiny::wm::shell_theme.panel_list.get_font();
    ASSERT_NE(font, nullptr);
    const std::string longest = "Graphics";
    XGlyphInfo extents;
    XftTextExtentsUtf8(tiny::get_display(), font,
                       reinterpret_cast<const FcChar8*>(longest.c_str()),
                       static_cast<int>(longest.size()), &extents);
    const int padding = tiny::wm::shell_theme.panel_list.padding_width;
    // the paddings with a pixel between them (no icon), the text, its margin
    // and the scroll bar
    EXPECT_EQ(attributes_of(menu.group_list).width,
              2 * padding + 1 + extents.xOff +
                      tiny::wm::shell_theme.menu_padding +
                      std::max(2, padding / 2));
}

TEST_F(ApplicationsMenuTest, a_group_is_as_wide_as_its_longest_name)
{
    open();
    const int narrow = attributes_of(menu.group_list).width;
    menu.unmap();
    apps.push_back(app("x.desktop", "X", {"AudioVideo"})); // Sound & Video

    open();

    EXPECT_GT(attributes_of(menu.group_list).width, narrow);
}

TEST_F(ApplicationsMenuTest, the_height_is_limited_by_the_screen)
{
    for (int i = 0; i < 100; ++i) {
        apps.push_back(app("a" + std::to_string(i), "A", {"Office"}));
    }
    menu.set_screen({0, 0, 800, 30 + 10 * row});

    open();

    // two thirds of the screen under the panel
    const int rows =
            (10 * row + 30 - tiny::wm::shell_theme.panel) * 2 / 3 / row;
    EXPECT_EQ(attributes_of(menu).height, rows * row);
    EXPECT_EQ(menu.app_list.visible_rows(), static_cast<size_t>(rows));
}

TEST_F(ApplicationsMenuTest, the_width_of_the_applications_is_limited)
{
    apps.push_back(app("long.desktop", std::string(300, 'W'), {"Office"}));
    menu.set_screen({0, 0, 900, 600});

    open();

    EXPECT_EQ(attributes_of(menu.app_list).width, 300);
}

TEST_F(ApplicationsMenuTest, the_pointer_over_a_group_shows_its_applications)
{
    open();

    send(menu.group_list.get_window(), motion(row + 1)); // Internet

    EXPECT_EQ(menu.group_list.get_selected(), 1u);
    EXPECT_EQ(menu.app_list.get_count(), 1u);
    EXPECT_EQ(app_text(0), "Firefox");
}

TEST_F(ApplicationsMenuTest, a_click_starts_the_application_and_closes_it)
{
    open();

    send(menu.app_list.get_window(), button(ButtonPress, row + 1));
    send(menu.app_list.get_window(), button(ButtonRelease, row + 1));

    EXPECT_EQ(launched, std::vector<std::string>{"inkscape.desktop"});
    EXPECT_FALSE(menu.get_maped());
}

TEST_F(ApplicationsMenuTest, keys_move_in_the_groups_first)
{
    open();
    EXPECT_FALSE(menu.in_applications());

    type_key(menu, XK_Down);

    EXPECT_EQ(menu.group_list.get_selected(), 1u);
    EXPECT_EQ(app_text(0), "Firefox");
    EXPECT_FALSE(menu.in_applications());
}

TEST_F(ApplicationsMenuTest, right_goes_to_the_applications_and_left_back)
{
    open();

    type_key(menu, XK_Right);
    EXPECT_TRUE(menu.in_applications());
    type_key(menu, XK_Down);
    EXPECT_EQ(menu.app_list.get_selected(), 1u);
    EXPECT_EQ(menu.group_list.get_selected(), 0u);

    type_key(menu, XK_Left);
    EXPECT_FALSE(menu.in_applications());
    type_key(menu, XK_Down);
    EXPECT_EQ(menu.group_list.get_selected(), 1u);
}

TEST_F(ApplicationsMenuTest, tab_switches_the_lists)
{
    open();

    type_key(menu, XK_Tab);
    EXPECT_TRUE(menu.in_applications());
    type_key(menu, XK_Tab);
    EXPECT_FALSE(menu.in_applications());
}

TEST_F(ApplicationsMenuTest, return_goes_to_the_applications_and_starts_one)
{
    open();

    type_key(menu, XK_Return);
    EXPECT_TRUE(menu.in_applications());
    EXPECT_TRUE(launched.empty());

    type_key(menu, XK_End);
    type_key(menu, XK_KP_Enter);

    EXPECT_EQ(launched, std::vector<std::string>{"inkscape.desktop"});
    EXPECT_FALSE(menu.get_maped());
}

TEST_F(ApplicationsMenuTest, the_other_keys_move_in_the_list)
{
    open();

    type_key(menu, XK_End);
    EXPECT_EQ(menu.group_list.get_selected(), 2u);
    type_key(menu, XK_Home);
    EXPECT_EQ(menu.group_list.get_selected(), 0u);
    type_key(menu, XK_Page_Down);
    EXPECT_EQ(menu.group_list.get_selected(), 2u);
    type_key(menu, XK_Page_Up);
    EXPECT_EQ(menu.group_list.get_selected(), 0u);
    type_key(menu, XK_Up);
    EXPECT_EQ(menu.group_list.get_selected(), 0u);
    type_key(menu, XK_a); // nothing
    EXPECT_EQ(menu.group_list.get_selected(), 0u);
    EXPECT_TRUE(menu.get_maped());
}

TEST_F(ApplicationsMenuTest, escape_closes_it)
{
    open();

    type_key(menu, XK_Escape);

    EXPECT_FALSE(menu.get_maped());
    EXPECT_TRUE(launched.empty());
}

TEST_F(ApplicationsMenuTest, the_pointer_over_an_application_takes_the_keys)
{
    open();

    send(menu.app_list.get_window(), motion(1)); // the selected one already
    EXPECT_TRUE(menu.in_applications());
    EXPECT_TRUE(menu.app_list.get_selection_shown());

    send(menu.group_list.get_window(), motion(row + 1));
    EXPECT_FALSE(menu.in_applications());
    EXPECT_FALSE(menu.app_list.get_selection_shown());
}

TEST_F(ApplicationsMenuTest, the_application_is_selected_only_with_the_keys)
{
    open();
    EXPECT_FALSE(menu.app_list.get_selection_shown());

    type_key(menu, XK_Right);
    EXPECT_TRUE(menu.app_list.get_selection_shown());

    type_key(menu, XK_Left);
    EXPECT_FALSE(menu.app_list.get_selection_shown());
    // the groups always show which one is open
    EXPECT_TRUE(menu.group_list.get_selection_shown());
}

TEST_F(ApplicationsMenuTest, the_keys_go_back_to_the_groups_when_it_opens)
{
    open();
    type_key(menu, XK_Right);
    menu.unmap();

    open();

    EXPECT_FALSE(menu.in_applications());
    EXPECT_FALSE(menu.app_list.get_selection_shown());
}

TEST_F(ApplicationsMenuTest, no_applications_is_an_empty_menu)
{
    apps.clear();

    open();
    type_key(menu, XK_Right);
    type_key(menu, XK_Return);
    type_key(menu, XK_Tab);

    EXPECT_TRUE(menu.get_groups().empty());
    EXPECT_EQ(menu.app_list.get_count(), 0u);
    EXPECT_FALSE(menu.in_applications());
    EXPECT_TRUE(launched.empty());
}

TEST_F(ApplicationsMenuTest, without_the_owner_it_is_empty)
{
    tiny::wm::ApplicationsMenu alone;
    alone.realize(root_window());

    alone.popup(0, 0);

    EXPECT_TRUE(alone.get_groups().empty());
    EXPECT_GT(attributes_of(alone).height, 0);
}

TEST_F(ApplicationsMenuTest, realize_twice_keeps_one_set_of_children)
{
    menu.realize(root_window());

    EXPECT_EQ(children_of(menu.get_window()).size(), 3u);
}

TEST_F(ApplicationsMenuTest, the_rows_have_the_icons_of_the_owner)
{
    apps[0].entry.icon = "gimp";
    std::vector<std::string> named;
    menu.named_icon = [&named](const std::string& name) {
        named.push_back(name);
        return tiny::wm::ApplicationsMenu::Icon{};
    };

    open();
    send(menu.group_list, Expose);
    send(menu.app_list, Expose);

    // the groups have no icons, an application without Icon is not asked for
    EXPECT_EQ(named, std::vector<std::string>{"gimp"});
}

TEST_F(ApplicationsMenuTest, an_icon_of_the_owner_is_drawn)
{
    apps[0].entry.icon = "gimp";
    const IconFiles files({"red"});
    tiny::wm::SymbolicIcons red(tiny::get_display(), root_window(),
                                {files.dir()});
    const int icon = tiny::wm::shell_theme.menu_icon;
    menu.named_icon = [&red, icon](const std::string& name) {
        const auto& made = red.get("red", icon, 0xFF0000);
        return name == "gimp" ? tiny::wm::ApplicationsMenu::Icon{made.picture,
                                                                 made.width,
                                                                 made.height}
                              : tiny::wm::ApplicationsMenu::Icon{};
    };

    open();
    send(menu.app_list, Expose);

    const int padding = tiny::wm::shell_theme.panel_list.padding_width;
    const Image image(menu.app_list.get_window(),
                      attributes_of(menu.app_list).width, row);
    EXPECT_EQ(image.at(padding + icon / 2, row / 2), 0xFF0000u);
}

TEST_F(ApplicationsMenuTest, an_application_with_no_icon_gets_the_generic_one)
{
    const IconFiles files({"application-x-executable"});
    tiny::wm::SymbolicIcons symbols(tiny::get_display(), root_window(),
                                    {files.dir()});
    menu.set_icons(&symbols);

    open();
    send(menu.app_list, Expose);

    const auto normal = static_cast<uint8_t>(tiny::Style::State::Normal);
    const int padding = tiny::wm::shell_theme.panel_list.padding_width;
    const int icon = tiny::wm::shell_theme.menu_icon;
    const Image image(menu.app_list.get_window(),
                      attributes_of(menu.app_list).width, 2 * row);
    // the second row: the first one is selected
    EXPECT_EQ(
            image.at(padding + icon / 2, row + row / 2),
            tiny::wm::lighter(tiny::wm::shell_theme.panel_list.get_fg(normal)));
}

TEST_F(ApplicationsMenuTest, the_lists_have_the_colors_of_the_panel)
{
    EXPECT_EQ(&menu.group_list.get_style(), &tiny::wm::shell_theme.panel_list);
    EXPECT_EQ(&menu.app_list.get_style(), &tiny::wm::shell_theme.panel_list);
}
