#pragma once

#include <functional>

#include "demo/registry.h"

namespace tiny::demo {

//! `theme set`: changes the variant of the theme of the toolkit, then
//! `repaint` brings it to the windows. Only a person can see the result.
void add_theme_commands(Registry& registry, std::function<void()> repaint);

} // namespace tiny::demo
