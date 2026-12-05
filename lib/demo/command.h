#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tiny::demo {

//! One command of a script, not yet looked up
struct Statement {
    std::vector<std::string> words; //!< the name and what follows it
    //! the `key=value` after the words, in their order
    std::vector<std::pair<std::string, std::string>> args;
    int line = 1; //!< of the script, from 1
};

/**
 * @short Split a script into its commands.
 *
 * Commands are separated by a line break or by `;`. A command is words and
 * then `key=value` arguments. A text with spaces is quoted: `"..."` (with
 * `\"`, `\\` and `\n`) or `'...'` (as it is); outside of quotes a `\` takes
 * the next character as it is, and at the end of a line it makes the command go
 * on in the next one. `#` at the start of a word begins a comment.
 *
 * False with the reason and the line in `error` when the script is wrong.
 */
bool parse_script(std::string_view script, std::vector<Statement>& out,
                  std::string& error);

} // namespace tiny::demo
