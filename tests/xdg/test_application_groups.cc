#include <gtest/gtest.h>

#include "xdg/application_groups.h"

namespace {

using Indexes = std::vector<size_t>;

tiny::xdg::Application app(const std::string& id,
                           const std::vector<std::string>& categories)
{
    tiny::xdg::Application application;
    application.id = id;
    application.entry.name = id;
    application.entry.categories = categories;
    return application;
}

size_t group_named(const std::string& name)
{
    size_t group = 0;
    while (group < tiny::xdg::application_group_count() &&
           tiny::xdg::application_group_name(group) != name) {
        ++group;
    }
    return group;
}

std::vector<std::string>
names_of(const std::vector<tiny::xdg::ApplicationGroup>& groups)
{
    std::vector<std::string> names;
    names.reserve(groups.size());
    for (const auto& group : groups) {
        names.push_back(group.name);
    }
    return names;
}

} // namespace

TEST(ApplicationGroupTest, the_main_categories_have_their_groups)
{
    using tiny::xdg::application_group_of;
    EXPECT_EQ(application_group_of({"Utility"}), group_named("Accessories"));
    EXPECT_EQ(application_group_of({"Development"}),
              group_named("Development"));
    EXPECT_EQ(application_group_of({"Education"}), group_named("Education"));
    EXPECT_EQ(application_group_of({"Game"}), group_named("Games"));
    EXPECT_EQ(application_group_of({"Graphics"}), group_named("Graphics"));
    EXPECT_EQ(application_group_of({"Network"}), group_named("Internet"));
    EXPECT_EQ(application_group_of({"Office"}), group_named("Office"));
    EXPECT_EQ(application_group_of({"Science"}), group_named("Science"));
    EXPECT_EQ(application_group_of({"Settings"}), group_named("Settings"));
    EXPECT_EQ(application_group_of({"AudioVideo"}),
              group_named("Sound & Video"));
    EXPECT_EQ(application_group_of({"System"}), group_named("System Tools"));
}

TEST(ApplicationGroupTest, audio_and_video_are_sound_and_video)
{
    EXPECT_EQ(tiny::xdg::application_group_of({"Audio"}),
              group_named("Sound & Video"));
    EXPECT_EQ(tiny::xdg::application_group_of({"Video"}),
              group_named("Sound & Video"));
}

TEST(ApplicationGroupTest, the_first_main_category_wins)
{
    EXPECT_EQ(tiny::xdg::application_group_of(
                      {"GTK", "Settings", "System", "Utility"}),
              group_named("Settings"));
    EXPECT_EQ(tiny::xdg::application_group_of({"System", "Settings"}),
              group_named("System Tools"));
}

TEST(ApplicationGroupTest, no_main_category_is_other)
{
    const size_t other = tiny::xdg::application_group_count() - 1;
    EXPECT_EQ(tiny::xdg::application_group_name(other), "Other");
    EXPECT_EQ(tiny::xdg::application_group_name(other + 1), "");
    EXPECT_EQ(tiny::xdg::application_group_of({}), other);
    EXPECT_EQ(tiny::xdg::application_group_of({"GTK", "X-NomadBSD"}), other);
    // the names are case sensitive, as the specification says
    EXPECT_EQ(tiny::xdg::application_group_of({"graphics"}), other);
}

TEST(ApplicationGroupsTest, the_groups_are_in_the_order_of_their_names)
{
    const std::vector<tiny::xdg::Application> apps = {
            app("a", {"System"}),  app("b", {"Game"}),
            app("c", {}),          app("d", {"Utility"}),
            app("e", {"Network"}), app("f", {"Audio", "Player"})};

    const auto groups = tiny::xdg::group_applications(apps);

    EXPECT_EQ(names_of(groups),
              (std::vector<std::string>{"Accessories", "Games", "Internet",
                                        "Sound & Video", "System Tools",
                                        "Other"}));
    EXPECT_EQ(groups[0].apps, Indexes{3});
    EXPECT_EQ(groups[5].apps, Indexes{2});
}

TEST(ApplicationGroupsTest, the_applications_keep_their_order)
{
    const std::vector<tiny::xdg::Application> apps = {
            app("a", {"Graphics"}), app("b", {"Office"}),
            app("c", {"Graphics"}), app("d", {"Graphics"})};

    const auto groups = tiny::xdg::group_applications(apps);

    ASSERT_EQ(groups.size(), 2u);
    EXPECT_EQ(groups[0].name, "Graphics");
    EXPECT_EQ(groups[0].apps, (Indexes{0, 2, 3}));
    EXPECT_EQ(groups[1].apps, Indexes{1});
}

TEST(ApplicationGroupsTest, no_applications_is_no_groups)
{
    EXPECT_TRUE(tiny::xdg::group_applications({}).empty());
    EXPECT_TRUE(tiny::xdg::group_applications({}, {"a.desktop"}).empty());
}

TEST(ApplicationGroupsTest, the_favorites_are_first_in_their_order)
{
    const std::vector<tiny::xdg::Application> apps = {
            app("a.desktop", {"Graphics"}), app("b.desktop", {"Office"}),
            app("c.desktop", {"Graphics"})};

    const auto groups = tiny::xdg::group_applications(
            apps, {"c.desktop", "gone.desktop", "a.desktop", "c.desktop"});

    ASSERT_EQ(groups.size(), 3u);
    EXPECT_EQ(groups[0].name, "Favorites");
    // not installed and twice are left out
    EXPECT_EQ(groups[0].apps, (Indexes{2, 0}));
    // a favorite is in its group too
    EXPECT_EQ(groups[1].apps, (Indexes{0, 2}));
}

TEST(ApplicationGroupsTest, no_installed_favorite_is_no_group_of_them)
{
    const std::vector<tiny::xdg::Application> apps = {
            app("a.desktop", {"Graphics"})};

    const auto groups = tiny::xdg::group_applications(apps, {"gone.desktop"});

    EXPECT_EQ(names_of(groups), std::vector<std::string>{"Graphics"});
}
