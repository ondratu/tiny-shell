#pragma once

#include <optional>
#include <string>
#include <vector>

#include "app/settings_form.h"
#include "wm/config.h"
#include "wm/keyboard.h"
#include "wm/monitors.h"
#include "wm/xresources.h"
#include "xdg/autostart.h"

namespace tiny::app {

/**
 * @short What the form of `tiny-settings` starts with: the values that the
 * configuration says now.
 *
 * `keyboard` is the one the form starts from (see `keyboard_of_config()`),
 * `data_dirs` are where the default wallpapers are. The default applications are not in it: `mimeapps.list` has them, not the
 * configuration (see `default_apps.h`).
 */
SettingsForm::Values settings_values(const wm::Config& config,
                                     const wm::Monitors& monitors,
                                     const wm::KeyboardNames& keyboard,
                                     const std::vector<std::string>& data_dirs);

/// The keyboard of the settings, when they have a layout; else nothing, and
/// the one that the X server has now is used.
std::optional<wm::KeyboardNames> keyboard_of_config(const wm::Config& config);

//! The layouts of the keyboard as the form made them and as it started with
struct KeyboardChoice {
    std::string layout; //!< `[keyboard] layout` the form has now
    std::string variant;
    std::string initial_layout; //!< and what it started with
    std::string initial_variant;
    //! `[keyboard] options` of the files: only the switch in it is replaced
    std::string options;
};

//! What saving the form changes in the file of the user
struct SettingsChanges {
    //! What to write, in the order of the file
    std::vector<wm::IniValue> values;
    bool wallpaper = false; //!< the file or the mode of the wallpaper changed
    bool keyboard = false;  //!< the layouts, the switch or the indicator
    bool cursor = false;    //!< the theme or the size of the pointer
    //! The switches that the running shell follows when it reads the file
    bool switches = false;
};

/**
 * @short The changes of `after` against `initial`, as the values to write.
 *
 * Only what differs. A choice whose first item ("") is the default is written
 * with the name of the default, so that a global file that has the key does
 * not apply again.
 */
SettingsChanges settings_changes(const SettingsForm::Values& initial,
                                 const SettingsForm::Values& after,
                                 const KeyboardChoice& keyboard);

//! The value of an option of `[xft]` in the form
const std::string& xft_value(const SettingsForm::Values& values,
                             wm::XftOption option);

//! The X resources that the changed options of `[xft]` say
std::vector<wm::ResourceChange> xft_changes(const SettingsForm::Values& initial,
                                            const SettingsForm::Values& after);

//! The programs of the autostart as the form lists them
std::vector<SettingsForm::Program>
autostart_programs(const std::vector<xdg::AutostartItem>& items);

/**
 * @short Turn on or off the programs of the autostart that the user switched
 * in the list.
 *
 * `programs` is the list of the form, in the order of `items`. False and `why`
 * when a file can't be written.
 */
bool save_autostart(const std::string& user_config_dir,
                    const std::vector<xdg::AutostartItem>& items,
                    const std::vector<SettingsForm::Program>& programs,
                    std::string& why);

} // namespace tiny::app
