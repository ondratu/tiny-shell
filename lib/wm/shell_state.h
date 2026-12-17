#pragma once

#include <string>

namespace tiny::wm {

//! What the shell keeps between two runs; it is not a setting, so it is not in
//! `tiny-shell.ini`
struct ShellState {
    bool notifications_quiet = false; //!< "Do Not Disturb" is on
};

/**
 * @short The file of the state: `$XDG_STATE_HOME/tiny-shell/state.ini`, or
 * `$HOME/.local/state/tiny-shell/state.ini`.
 *
 * Empty when neither variable gives an absolute path.
 */
std::string state_file(const char* state_home, const char* home);

//! The state in the file; the defaults for a file that is missing or wrong
ShellState read_state(const std::string& file);

//! Write the state (its directory is made); false when it can't be written
bool write_state(const std::string& file, const ShellState& state);

} // namespace tiny::wm
