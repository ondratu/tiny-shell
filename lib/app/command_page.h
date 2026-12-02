#pragma once

#include <vector>

#include "app/settings_form.h"
#include "wm/config.h"

namespace tiny::app {

/**
 * @short The page of tiny-settings with the commands of the main menu.
 *
 * Lock Screen, Restart and Shutdown have a command; Suspend and Hibernate have
 * a choice too, whether the item can be in the menu at all. An empty command is
 * automatic: the key is not in the file, so the shell takes logind or the
 * command of the system (`tiny-lock` for the lock).
 */
SettingsForm::PluginRow command_page(const SettingsForm::Values& values);

//! Take the values of the page into the values of the form
void read_command_page(const SettingsForm::PluginRow& page,
                       SettingsForm::Values& values);

//! `values` with the commands that the configuration names
SettingsForm::Values with_commands(SettingsForm::Values values,
                                   const wm::Config& config);

/**
 * @short What to write to the file of the user so that the commands get from
 * `before` to `after`.
 *
 * Only what differs. A command that is now automatic is taken out of the file
 * (a global file that has the key then applies again); a hidden Suspend or
 * Hibernate is written as an empty command.
 */
std::vector<wm::IniValue> command_changes(const SettingsForm::Values& before,
                                          const SettingsForm::Values& after);

} // namespace tiny::app
