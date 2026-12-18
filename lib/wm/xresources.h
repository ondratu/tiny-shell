#pragma once

#include <X11/Xlib.h>

#include <string>
#include <vector>

#include "wm/config.h"

namespace tiny::wm {

//! A line `name: value` of the X resources; an empty value removes the line
struct ResourceChange {
    std::string name;
    std::string value;

    bool operator==(const ResourceChange& other) const
    {
        return name == other.name && value == other.value;
    }
};

/**
 * @short The text of X resources with the changes made.
 *
 * A line of `current` that has a name of a change is dropped; the changes
 * with a value come at the end. The other lines stay as they are.
 */
std::string merge_resources(const std::string& current,
                            const std::vector<ResourceChange>& changes);

/**
 * @short The resources `Xft.*` for a value of an option of `[xft]`.
 *
 * A value that is not set gives lines to remove (so the programs keep what
 * the system says). Hinting makes two resources: `Xft.hinting` and
 * `Xft.hintstyle`.
 */
std::vector<ResourceChange> xft_resources(XftOption option,
                                          const std::string& value);

//! The resources for the options of `[xft]` that the configuration sets
std::vector<ResourceChange> xft_resources(const Config& config);

/**
 * @short The resources for a reload of the settings: `before` is what was
 * published, `now` what the files say.
 *
 * Nothing when the options of `[xft]` are the same. Else the options that
 * are set now, and the resources of an option that was set and is not any
 * more are removed (the programs then keep what the system says).
 */
std::vector<ResourceChange> xft_reload_changes(const Config& before,
                                               const Config& now);

/**
 * @short The resource `Xft.dpi` for the scale of the shell.
 *
 * 96 dpi times the scale, as XSETTINGS tells it, also at the scale 1: the
 * value of an earlier session (a bigger scale) must not stay.
 */
std::vector<ResourceChange> dpi_resources(double scale);

/**
 * @short The DPI that the programs of the display use for text.
 *
 * `Xft.dpi` of the resources of the connection (what Xft reads), `fallback`
 * when it is not there or is not a sensible number (1 to 1000).
 */
double xft_dpi(::Display* display, double fallback);

/**
 * @short Put the changes into `RESOURCE_MANAGER` of the root window.
 *
 * What `xrdb -merge` does, without `xrdb`: the other resources stay. Xft
 * reads them when a program opens its first font, so a program that runs
 * keeps its look and the ones that start later get the new one. The database
 * of resources of `display` is replaced too (Xlib reads the property only
 * when it opens the connection), so the fonts that the caller opens next
 * follow the changes. False when the property can't be read whole.
 */
bool publish_resources(::Display* display,
                       const std::vector<ResourceChange>& changes);

//! Free the database of resources that `publish_resources` gave to `display`
//! (call it before the connection is closed; it is harmless when there is
//! none)
void release_resources(::Display* display);

} // namespace tiny::wm
