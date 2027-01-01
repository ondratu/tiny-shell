#pragma once

#include <sys/types.h>

#include <string>
#include <vector>

namespace tiny {

//! How many exit statuses of ended children `child_ended()` remembers
constexpr int kept_statuses = 16;

/**
 * @short Start the program argv[0] with arguments in a new session.
 *
 * No shell is involved: argv[0] is searched in PATH and the arguments are
 * passed as they are. The program does not die with its parent and does not
 * share its terminal.
 *
 * A non-empty `directory` becomes the working directory of the program.
 * `environment` changes the environment of the program: "NAME=value" sets a
 * variable, "NAME" (no equal sign) removes it.
 *
 * Returns the pid of the child. When the program can't be started (empty
 * argv, fork, chdir or exec failure) returns -1 and sets errno.
 */
pid_t spawn(const std::vector<std::string>& argv,
            const std::string& directory = "",
            const std::vector<std::string>& environment = {});

/**
 * @short Start the program like `spawn()` and read what it writes.
 *
 * The standard output of the program is a pipe; `*output` is the end that
 * reads it (it does not block and is closed on `exec`; the caller closes it).
 * A program that writes after the caller is gone gets SIGPIPE, and on Linux it
 * is killed when the caller ends. The standard error is `/dev/null`; so is the standard input, unless `input`
 * has a text (at most 4096 bytes), which the program reads from it: a password
 * does not belong on the command line, where `ps` shows it. Returns the pid
 * of the child, or -1 and sets errno (nothing is opened then; EMSGSIZE for a
 * longer `input`).
 */
pid_t spawn_capture(const std::vector<std::string>& argv, int* output,
                    const std::string& input = "");

/// Run a shell command line (pipes, variables, ~) with `/bin/sh -c`.
pid_t spawn_shell(const std::string& command);

/**
 * @short Run what the user typed: a program with arguments or a command line.
 *
 * A text of words only is started without a shell, so a program that does not
 * exist is reported (-1, errno ENOENT). A text with anything the shell
 * understands (quotes, pipes, variables, `~`, `*`, `VAR=value cmd`) goes to
 * `spawn_shell`, which can't tell, because the shell itself starts.
 */
pid_t spawn_command(const std::string& text);

/**
 * @short The program `name` that is next to the running program.
 *
 * When `argv0` has a directory (the build directory, an installation that is
 * not in PATH) it is the path of `name` there, if that file can be executed;
 * else just `name`, which is searched in PATH. The path is resolved, so a
 * change of the working directory does not break it.
 */
std::string sibling_program(const char* argv0, const std::string& name);

/**
 * @short Whether the child `pid` has ended; `status` is its wait status
 * (`WIFEXITED`, `WEXITSTATUS`...).
 *
 * `reap_children()` collects every child, so it keeps the status of the last
 * `kept_statuses` ones that ended (also those that ended before this is
 * asked, so there is no race with `spawn()`). False while the child runs and
 * for a pid it does not know.
 */
bool child_ended(pid_t pid, int* status);

/// Collect finished children (SIGCHLD) so they do not stay as zombies.
void reap_children();

} // namespace tiny
