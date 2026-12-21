#pragma once

#include <string>
#include <vector>

namespace tiny::wm {

//! Is a name of a GTK theme usable: a name of a directory in `themes/` (no
//! slash, no dots at the start, no control characters)
bool valid_gtk_theme(const std::string& name);

/**
 * @short The names of the GTK 3 themes that are installed: the directories
 * (or links to them) `themes/<name>/gtk-3.0/gtk.css` of the data directories
 * and `~/.themes`. Sorted, each name once.
 */
std::vector<std::string>
installed_gtk_themes(const std::vector<std::string>& data_dirs,
                     const char* home);

} // namespace tiny::wm
