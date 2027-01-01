#pragma once

#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "wm/config.h"

namespace tiny::app {

/**
 * @short The command line of a program that takes no arguments.
 *
 * Nothing when there are no arguments (the program runs). `--help` prints
 * `usage: <program>`, the description and the address of the documentation to
 * `out` and gives 0; any other
 * argument prints the same to `err` and gives 2. The description ends with a
 * new line.
 */
std::optional<int> no_arguments(const std::vector<std::string>& args,
                                const char* program, const char* description,
                                std::FILE* out, std::FILE* err);

/// The arguments of `main()` without the name of the program
std::vector<std::string> arguments_of(int argc, char** argv);

/**
 * @short The settings of the files of the user and of the system, found by
 * `XDG_CONFIG_HOME`, `XDG_CONFIG_DIRS` and `HOME`.
 *
 * What is wrong in the files is reported to `err` as `program: problem`, and
 * the defaults work. `files` gets the files that were read.
 */
wm::Config load_user_config(const char* program, std::FILE* err,
                            std::vector<std::string>* files = nullptr);

} // namespace tiny::app
