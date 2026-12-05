#include "demo/runner.h"

namespace tiny::demo {

Runner::Runner(const Registry& registry_arg, Output output_arg,
               bool strict_arg):
    registry(registry_arg), output(std::move(output_arg)), strict(strict_arg)
{}

bool Runner::load(const std::string& script)
{
    std::vector<Statement> statements;
    std::string error;
    steps.clear();
    if (parse_script(script, statements, error)) {
        for (const Statement& statement : statements) {
            auto invocation = registry.resolve(statement, error);
            if (!invocation) {
                error.insert(0,
                             "line " + std::to_string(statement.line) + ": ");
                break;
            }
            steps.push_back(std::move(*invocation));
        }
        if (steps.size() == statements.size()) {
            return true;
        }
    }
    steps.clear();
    wrong = true;
    output(reply_line("", Result::error(error)));
    return false;
}

void Runner::start(std::function<void()> finished)
{
    on_finished = std::move(finished);
    advance();
}

void Runner::advance()
{
    // a loop, not a recursion: a command may give its result at once
    while (!wrong && current < steps.size()) {
        const size_t index = current;
        waiting = true;
        starting = true;
        const std::weak_ptr<bool> guard = alive;
        steps[index].command->run(steps[index].args,
                                  [this, guard, index](const Result& result) {
                                      if (!guard.expired()) {
                                          on_result(index, result);
                                      }
                                  });
        starting = false;
        if (waiting) {
            return; // on_result() goes on
        }
    }
    is_done = true;
    if (on_finished) {
        const std::function<void()> function = std::move(on_finished);
        on_finished = nullptr;
        function();
    }
}

void Runner::on_result(size_t index, const Result& result)
{
    if (!waiting || index != current) {
        return; // a second result of a command
    }
    waiting = false;
    ++current;
    output(reply_line(steps[index].command->name, result));
    wrong = wrong || result.outcome == Outcome::Error;
    failed = failed || result.outcome == Outcome::Fail ||
             (strict && result.outcome == Outcome::Unsupported);
    if (!starting) {
        advance();
    }
}

void Runner::abort(const std::string& reason)
{
    if (!waiting) {
        return;
    }
    waiting = false;
    failed = true;
    output(reply_line(steps[current].command->name, Result::fail(reason)));
    current = steps.size();
    advance(); // calls what waits for the end
}

int Runner::exit_status() const
{
    if (wrong) {
        return 2;
    }
    return failed || !is_done ? 1 : 0;
}

} // namespace tiny::demo
