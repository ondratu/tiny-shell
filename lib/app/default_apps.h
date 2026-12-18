#pragma once

#include <array>
#include <string>
#include <vector>

#include "app/settings_form.h"
#include "xdg/application_index.h"
#include "xdg/mime_apps.h"

namespace tiny::app {

//! The member of the values that has the id of a desktop file
using ValueMember = std::string SettingsForm::Values::*;

//! A kind of the default applications that the form sets, with its field and
//! the member of the values that has the id of the desktop file
struct DefaultKindRow {
    SettingsForm::Field field;
    xdg::DefaultKind kind;
    ValueMember value;
};

//! The file manager, the web browser and the viewer of pictures
inline constexpr std::array<DefaultKindRow, 3> default_kind_rows = {
        {{SettingsForm::Field::FileManager, xdg::DefaultKind::FileManager,
          &SettingsForm::Values::file_manager},
         {SettingsForm::Field::WebBrowser, xdg::DefaultKind::WebBrowser,
          &SettingsForm::Values::web_browser},
         {SettingsForm::Field::ImageViewer, xdg::DefaultKind::ImageViewer,
          &SettingsForm::Values::image_viewer}}};

/**
 * @short The values with the default applications that the files of the
 * associations (see `xdg::mimeapps_files()`) name now.
 */
SettingsForm::Values
with_default_applications(SettingsForm::Values values,
                          const std::vector<std::string>& association_files,
                          const std::vector<xdg::Application>& installed);

/**
 * @short The programs that the field of a kind offers: the ones that can be
 * seen in a menu and open the kind, and the one that is the default now
 * (`current`), even if it is not one of them (a hidden handler).
 */
std::vector<SettingsForm::AppOption>
application_options(const DefaultKindRow& kind,
                    const std::vector<xdg::Application>& installed,
                    const std::string& current);

/**
 * @short Make the applications that the user chose the default ones: what
 * `mimeapps.list` says, not the file of the shell.
 *
 * Only the kinds that differ from `initial` are set (and a kind with no
 * choice never), by `xdg-mime default` run as `program`. False and `why` when
 * a program is not installed or the setting failed; the kinds before it stay
 * set.
 */
bool save_default_applications(const SettingsForm::Values& initial,
                               const SettingsForm::Values& chosen,
                               const std::vector<xdg::Application>& installed,
                               const std::string& program, std::string& why);

} // namespace tiny::app
