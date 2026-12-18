#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "xdg/desktop_entry.h"

namespace tiny::xdg {

/// One installed application found in an `applications` directory.
struct Application {
    std::string id;   //!< desktop file id, e.g. "kde-okular.desktop"
    std::string path; //!< the file the entry was read from
    DesktopEntry entry;
};

/**
 * @short The `applications` directories in the order of priority.
 *
 * `$XDG_DATA_HOME` (or `$HOME/.local/share`) first, then `$XDG_DATA_DIRS`
 * (or `/usr/local/share:/usr/share`). Pass the values of the variables, null
 * or empty means unset. Relative paths are ignored (as the specification
 * says) and a directory is listed only once.
 */
std::vector<std::string> application_dirs(const char* data_home,
                                          const char* data_dirs,
                                          const char* home);

//! The directory added to `$XDG_DATA_DIRS` when it is set (see below)
inline constexpr const char* local_share_dir = "/usr/local/share";

/**
 * @short `$XDG_DATA_DIRS` with `dir` at the end, when the variable is set.
 *
 * The default of the variable already has the usual directories, a set one
 * may not. Empty string means unset (use the default).
 */
std::string data_dirs_with(const char* data_dirs, const std::string& dir);

/**
 * @short The XDG data directories of this process: the ones of the
 * environment, and `local_share_dir` after them.
 *
 * What `data_dir_list` gives for `$XDG_DATA_HOME`, `$XDG_DATA_DIRS` (with the
 * local directory at the end) and `$HOME`. For the files that the shell
 * installs (icons, wallpapers).
 */
std::vector<std::string> default_data_dirs();

/**
 * @short Does `program` exist as an executable file?
 *
 * A name with a slash is a path (relative to the working directory), other
 * names are looked up in the directories of `path`.
 */
bool executable_exists(std::string_view program, std::string_view path);

/**
 * @short The language of the names in the desktop files: the first of
 * `$LC_ALL`, `$LC_MESSAGES` and `$LANG` that is set and not empty, else an
 * empty string. Pass it to `ApplicationIndex::scan`.
 */
std::string message_locale();

/**
 * @short The applications the user can start, sorted by name.
 *
 * A file in an earlier directory hides the file with the same id in a later
 * one (also when it is Hidden), a file that can't be read hides nothing.
 * Entries with a missing TryExec binary are dropped, and so are the entries
 * that the current desktop does not show (`OnlyShowIn`, `NotShowIn`). The
 * names are sorted by `strcoll`, so call `setlocale(LC_COLLATE, "")` for the
 * order of the user.
 */
class ApplicationIndex {
  public:
    /// Read the directories (the earlier wins) and replace the content.
    /// The desktops are `$XDG_CURRENT_DESKTOP` (unset is no desktop: only
    /// the entries without `OnlyShowIn`), TryExec is looked up in `$PATH`.
    void scan(const std::vector<std::string>& dirs,
              std::string_view locale = "");

    /// The same with the desktops (the colon separated list of
    /// `$XDG_CURRENT_DESKTOP`) and the directories of TryExec given.
    void scan(const std::vector<std::string>& dirs, std::string_view locale,
              std::string_view desktops, std::string_view path);

    const std::vector<Application>& applications() const { return apps; }

  private:
    std::vector<Application> apps;
};

} // namespace tiny::xdg
