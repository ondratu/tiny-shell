#include "xdg/application_groups.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace tiny::xdg {

namespace {

// In the order of the names: the menu shows them so; Other is the last one
constexpr const char* group_names[] = {
        "Accessories", "Development",   "Education",    "Games",
        "Graphics",    "Internet",      "Office",       "Science",
        "Settings",    "Sound & Video", "System Tools", "Other"};

constexpr size_t group_count = sizeof(group_names) / sizeof(group_names[0]);

struct MainCategory {
    const char* category;
    size_t group; //!< in `group_names`
};

constexpr MainCategory main_categories[] = {
        {"Utility", 0},  {"Development", 1}, {"Education", 2}, {"Game", 3},
        {"Graphics", 4}, {"Network", 5},     {"Office", 6},    {"Science", 7},
        {"Settings", 8}, {"AudioVideo", 9},  {"Audio", 9},     {"Video", 9},
        {"System", 10}};

} // namespace

size_t application_group_count()
{
    return group_count;
}

std::string_view application_group_name(size_t group)
{
    return group < group_count ? group_names[group] : "";
}

size_t application_group_of(const std::vector<std::string>& categories)
{
    for (const std::string& category : categories) {
        for (const MainCategory& main : main_categories) {
            if (category == main.category) {
                return main.group;
            }
        }
    }
    return group_count - 1; // Other
}

std::vector<ApplicationGroup>
group_applications(const std::vector<Application>& apps,
                   const std::vector<std::string>& favorites)
{
    std::vector<ApplicationGroup> result;
    result.reserve(group_count + 1);

    ApplicationGroup favorite_group{"Favorites", {}};
    for (const std::string& id : favorites) {
        const auto it = std::find_if(
                apps.begin(), apps.end(),
                [&id](const Application& app) { return app.id == id; });
        const auto index = static_cast<size_t>(it - apps.begin());
        if (it != apps.end() &&
            std::find(favorite_group.apps.begin(), favorite_group.apps.end(),
                      index) == favorite_group.apps.end()) {
            favorite_group.apps.push_back(index);
        }
    }
    if (!favorite_group.apps.empty()) {
        result.push_back(std::move(favorite_group));
    }

    std::vector<ApplicationGroup> by_category(group_count);
    for (size_t i = 0; i < group_count; ++i) {
        by_category[i].name = group_names[i];
    }
    for (size_t i = 0; i < apps.size(); ++i) {
        by_category[application_group_of(apps[i].entry.categories)]
                .apps.push_back(i);
    }
    for (ApplicationGroup& group : by_category) {
        if (!group.apps.empty()) {
            result.push_back(std::move(group));
        }
    }
    return result;
}

} // namespace tiny::xdg
