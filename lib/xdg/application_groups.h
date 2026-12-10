#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "xdg/application_index.h"

namespace tiny::xdg {

//! A group of applications in the menu of the applications
struct ApplicationGroup {
    std::string name;         //!< what the menu shows, e.g. "Graphics"
    std::vector<size_t> apps; //!< indexes into the applications, in their order
};

/**
 * @short The group of the main category of an application, a number below
 * `application_group_count()`.
 *
 * The main categories of the Desktop Menu Specification are the groups
 * (`Audio` and `Video` are in `AudioVideo`); the first one in `Categories`
 * wins. An application with none is in the last group, Other.
 */
size_t application_group_of(const std::vector<std::string>& categories);

//! The number of the groups by the categories, Other included
size_t application_group_count();

//! The name of a group by the categories; "" for a wrong number
std::string_view application_group_name(size_t group);

/**
 * @short The applications in groups by their main category.
 *
 * Favorites first (the installed ones of `favorites`, desktop file ids, in
 * their order), then the groups by the categories in the order of their
 * names and Other last. An application is in one group of the categories;
 * a group with no application is left out. The applications keep their order
 * (the index sorts them by name).
 */
std::vector<ApplicationGroup>
group_applications(const std::vector<Application>& apps,
                   const std::vector<std::string>& favorites = {});

} // namespace tiny::xdg
