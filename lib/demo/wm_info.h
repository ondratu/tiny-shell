#pragma once

#include <optional>
#include <string>
#include <vector>

#include "demo/registry.h"
#include "display.h"

namespace tiny::demo {

//! The window manager of a screen, as EWMH tells it
struct WmInfo {
    //! The window of `_NET_SUPPORTING_WM_CHECK`, None without a manager that
    //! follows EWMH
    ::Window check = None;
    std::string name;                   //!< `_NET_WM_NAME` of that window
    std::vector<std::string> supported; //!< `_NET_SUPPORTED`

    bool supports(const std::string& atom) const;
};

//! A property that was left by a manager that is gone is not believed
WmInfo read_wm_info(const tiny::Display& display);

//! What the session says about itself: the variables of the environment (null
//! means unset) and whether the server is an Xwayland
Json session_info(const char* session_type, const char* desktop,
                  const char* wayland_display, bool xwayland);

//! `wm info`; the display must be open when the command runs, not before
void add_wm_commands(Registry& registry);

} // namespace tiny::demo
