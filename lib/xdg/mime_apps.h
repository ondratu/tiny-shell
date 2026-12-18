#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "xdg/application_index.h"

namespace tiny::xdg {

/**
 * @short The kinds of programs that the user chooses as the default one.
 *
 * Each kind is a few MIME types that are set together: a browser opens the
 * web addresses and the pages, a picture viewer the common picture formats.
 */
enum class DefaultKind { FileManager, WebBrowser, ImageViewer };

/// The MIME types of a kind; the first one is the one that is asked.
const std::vector<std::string>& default_kind_types(DefaultKind kind);

/**
 * @short The `mimeapps.list` files of the Association specification, in the
 * order of priority.
 *
 * For each configuration directory the file of the current desktop
 * (`<desktop>-mimeapps.list`, in lower case, for every desktop of
 * `desktops`) and then `mimeapps.list`; the same for `applications/` in each
 * data directory. `desktops` is the value of `$XDG_CURRENT_DESKTOP`.
 */
std::vector<std::string>
mimeapps_files(const std::vector<std::string>& config_dirs,
               const std::vector<std::string>& data_dirs,
               std::string_view desktops);

/**
 * @short The application that opens a MIME type.
 *
 * The first installed application of `[Default Applications]` in the files,
 * else one of `[Added Associations]`, else the first application of `apps`
 * that lists the type in `MimeType` (the order of `apps`); an application
 * that `[Removed Associations]` takes away is skipped in the last two. The
 * result is the id of the desktop file, empty when nothing opens the type.
 */
std::string default_application(const std::vector<std::string>& files,
                                const std::vector<Application>& apps,
                                const std::string& mime);

/// The applications of `apps` that list the MIME type, in the order of `apps`.
std::vector<const Application*>
applications_for(const std::vector<Application>& apps, const std::string& mime);

/**
 * @short Whether `id` can be a desktop file id: a name that ends with
 * `.desktop`, has no slash, no blank or control character, no `;` and no leading dash.
 */
bool valid_desktop_id(std::string_view id);

/**
 * @short Make an application the default one of a kind, with `xdg-mime`.
 *
 * Only the types of the kind that the application lists in `MimeType` are
 * set, so a viewer of PNG that cannot open WebP does not get it. `xdg-mime`
 * writes `~/.config/mimeapps.list`, so every program that follows the
 * specification sees the change. `program` is `xdg-mime` or a path. Returns
 * false and tells why in `error` when the application lists no type of the
 * kind, or when the program can't be run or fails.
 */
bool set_default_application(const Application& app, DefaultKind kind,
                             const std::string& program, std::string* error);

} // namespace tiny::xdg
