#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "demo/registry.h"

namespace tiny::demo {

/**
 * @short Runs the commands of a script, one after the other.
 *
 * The whole script is looked up before its first command runs, so a script
 * with a wrong command does nothing. A command whose arguments turn out to be
 * wrong while it runs ends the script.
 */
class Runner {
  public:
    using Output = std::function<void(const std::string& line)>;

    //! `strict`: a command that is not supported counts as failed
    Runner(const Registry& registry, Output output, bool strict);

    //! False when the script is wrong; the reason goes to the output
    bool load(const std::string& script);

    //! Run what was loaded; `finished` is called once after the last reply
    void start(std::function<void()> finished);

    //! End the script before its end: the command that waits fails with the
    //! reason
    void abort(const std::string& reason);

    bool done() const { return is_done; }

    /**
     * @short The exit status of the program.
     *
     * 0 when all passed, 1 when a check failed (or the script did not come to
     * its end), 2 for a wrong command or script.
     */
    int exit_status() const;

  private:
    void advance();
    void on_result(size_t index, const Result& result);

    const Registry& registry;
    Output output;
    bool strict;
    std::vector<Invocation> steps;
    size_t current = 0;
    bool waiting = false;  //!< for the result of the current step
    bool starting = false; //!< inside of the call of a command
    bool is_done = false;
    bool failed = false;
    bool wrong = false;
    std::function<void()> on_finished;
    //! a result that comes when the runner is gone is ignored
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
};

} // namespace tiny::demo
