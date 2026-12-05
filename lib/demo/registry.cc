#include "demo/registry.h"

#include <algorithm>
#include <cerrno>
#include <cstdlib>

namespace tiny::demo {

const char* outcome_name(Outcome outcome)
{
    switch (outcome) {
        case Outcome::Ok:
            return "ok";
        case Outcome::Fail:
            return "fail";
        case Outcome::Unsupported:
            return "unsupported";
        case Outcome::Manual:
            return "manual";
        case Outcome::Error:
            break;
    }
    return "error";
}

Result Result::ok(Json data)
{
    return {Outcome::Ok, "", std::move(data)};
}

Result Result::fail(std::string reason, Json data)
{
    return {Outcome::Fail, std::move(reason), std::move(data)};
}

Result Result::unsupported(std::string reason, Json data)
{
    return {Outcome::Unsupported, std::move(reason), std::move(data)};
}

Result Result::manual(std::string reason, Json data)
{
    return {Outcome::Manual, std::move(reason), std::move(data)};
}

Result Result::error(std::string reason)
{
    return {Outcome::Error, std::move(reason), Json::object()};
}

std::string reply_line(const std::string& command, const Result& result)
{
    Json line = Json::object();
    line.set("command", command);
    line.set("status", outcome_name(result.outcome));
    if (!result.reason.empty()) {
        line.set("reason", result.reason);
    }
    line.set("data", result.data);
    return line.dump();
}

std::string event_line(const std::string& event, const Json& data)
{
    Json line = Json::object();
    line.set("event", event);
    line.set("data", data);
    return line.dump();
}

std::string Args::get(const std::string& name,
                      const std::string& fallback) const
{
    const auto it = values.find(name);
    return it == values.end() ? fallback : it->second;
}

std::optional<long> Args::integer(const std::string& name, long fallback,
                                  long min, long max) const
{
    if (!has(name)) {
        return fallback;
    }
    const std::string text = get(name);
    char* end = nullptr;
    errno = 0;
    const long value = std::strtol(text.c_str(), &end, 10);
    if (text.empty() || *end != '\0' || errno != 0 || value < min ||
        value > max) {
        return std::nullopt;
    }
    return value;
}

std::optional<bool> Args::flag(const std::string& name, bool fallback) const
{
    if (!has(name)) {
        return fallback;
    }
    const std::string text = get(name);
    if (text == "1" || text == "on" || text == "yes" || text == "true") {
        return true;
    }
    if (text == "0" || text == "off" || text == "no" || text == "false") {
        return false;
    }
    return std::nullopt;
}

void Registry::add(CommandSpec command)
{
    commands.push_back(std::move(command));
}

namespace {

//! The number of words of the name when the statement starts with it, else 0
size_t name_length(const std::string& name,
                   const std::vector<std::string>& words)
{
    std::string start;
    for (size_t i = 0; i < words.size(); ++i) {
        start += (i == 0 ? "" : " ") + words[i];
        if (start == name) {
            return i + 1;
        }
    }
    return 0;
}

} // namespace

std::optional<Invocation> Registry::resolve(const Statement& statement,
                                            std::string& error) const
{
    const CommandSpec* found = nullptr;
    size_t used = 0;
    for (const CommandSpec& command : commands) {
        const size_t length = name_length(command.name, statement.words);
        if (length > used) { // the longest name wins
            found = &command;
            used = length;
        }
    }
    if (found == nullptr) {
        std::string typed;
        for (const std::string& word : statement.words) {
            typed += (typed.empty() ? "" : " ") + word;
        }
        error = "unknown command '" + typed + "'";
        return std::nullopt;
    }

    std::map<std::string, std::string> values;
    size_t word = used;
    for (const Param& param : found->params) {
        if (param.positional && word < statement.words.size()) {
            values[param.name] = statement.words[word++];
        }
    }
    if (word < statement.words.size()) {
        error = found->name + ": '" + statement.words[word] +
                "' is one word too many";
        return std::nullopt;
    }
    for (const auto& arg : statement.args) {
        const bool known = std::any_of(
                found->params.begin(), found->params.end(),
                [&arg](const Param& param) { return param.name == arg.first; });
        if (!known) {
            error = found->name + ": no argument '" + arg.first + "'";
            return std::nullopt;
        }
        if (!values.emplace(arg.first, arg.second).second) {
            error = found->name + ": '" + arg.first + "' is given twice";
            return std::nullopt;
        }
    }
    for (const Param& param : found->params) {
        if (param.required && values.count(param.name) == 0) {
            error = found->name + ": '" + param.name + "' is missing";
            return std::nullopt;
        }
    }
    Args args(std::move(values));
    if (found->check) {
        const std::string wrong = found->check(args);
        if (!wrong.empty()) {
            error = found->name + ": " + wrong;
            return std::nullopt;
        }
    }
    return Invocation{found, std::move(args)};
}

void Registry::run(const std::string& command, const Done& done) const
{
    std::vector<Statement> statements;
    std::string error;
    if (!parse_script(command, statements, error)) {
        done(Result::error(error));
        return;
    }
    if (statements.size() != 1) {
        done(Result::error("not one command"));
        return;
    }
    const auto invocation = resolve(statements.front(), error);
    if (!invocation) {
        done(Result::error(error));
        return;
    }
    invocation->command->run(invocation->args, done);
}

std::string Registry::listing() const
{
    std::string rv;
    for (const CommandSpec& command : commands) {
        rv += command.name;
        for (const Param& param : command.params) {
            std::string shown = param.positional ? "<" + param.name + ">"
                                                 : param.name + "=...";
            if (!param.required) {
                shown.insert(0, 1, '[');
                shown += ']';
            }
            rv += ' ';
            rv += shown;
        }
        rv += "\n    " + command.help + "\n";
        for (const Param& param : command.params) {
            rv += "      " + param.name + ": " + param.help + "\n";
        }
    }
    return rv;
}

} // namespace tiny::demo
