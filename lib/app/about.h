#pragma once

#include <string>
#include <vector>

#include "widget.h"
#include "wm/system_info.h"

namespace tiny::app {

//! The name of the shell, the title of `tiny-about`
inline constexpr const char* about_title = "Tiny Shell";

//! The address of the project
inline constexpr const char* about_project =
        "https://github.com/ondratu/tiny-shell";

//! The license of the shell
inline constexpr const char* about_license = "BSD 2-Clause License";

/**
 * @short The lines under the name of the shell in the about window: what it
 * is, the version, the system and the kernel, the license and the address.
 *
 * Only the lines that have something to tell are there, so the system that
 * is not known is told ("System unknown") and the kernel is left out when it
 * is not known.
 */
std::vector<std::string> about_lines(const std::string& version,
                                     const wm::SystemInfo& info);

//! The sizes of the about window in pixels
struct AboutMetrics {
    int margin = 24;
    int logo_size = 96;
    int title_size = 26;
    int line_size = 14;
    int line_gap = 6;
    int button_width = 120;
    int button_height = 32;
    int window_width = 380;

    //! Every size multiplied by the factor, rounded, and at least a pixel
    static AboutMetrics scaled(double factor);

    //! The height of the window with this many lines of text
    int window_height(size_t lines) const;

    //! The button Close, at the bottom of a window of this size
    Rect button(int width, int height) const;
};

//! Whether the key closes the window: Escape, Return, Ctrl+Q and Ctrl+W
bool about_closes(unsigned long keysym, bool control);

} // namespace tiny::app
