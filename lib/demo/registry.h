#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "demo/command.h"
#include "demo/json.h"

namespace tiny::demo {

/**
 * @short What a command found out.
 *
 * `Fail`: what was observed is wrong. `Unsupported`: the environment does not
 * offer what the command needs. `Manual`: only a person can see whether it is
 * right. `Error`: the command itself is wrong.
 */
enum class Outcome { Ok, Fail, Unsupported, Manual, Error };

const char* outcome_name(Outcome outcome);

struct Result {
    Outcome outcome = Outcome::Ok;
    std::string reason; //!< why, or what a person has to look at
    Json data = Json::object();

    static Result ok(Json data = Json::object());
    static Result fail(std::string reason, Json data = Json::object());
    static Result unsupported(std::string reason, Json data = Json::object());
    static Result manual(std::string reason, Json data = Json::object());
    static Result error(std::string reason);
};

//! The line of JSON of a result, without the line break
std::string reply_line(const std::string& command, const Result& result);

//! The line of JSON of something that happened by itself
std::string event_line(const std::string& event, const Json& data);

//! Where the events of the features go
using Emit = std::function<void(const std::string& event, const Json& data)>;

//! The arguments of one run of a command, by the names of its parameters
class Args {
  public:
    Args() = default;
    explicit Args(std::map<std::string, std::string> values_arg):
        values(std::move(values_arg))
    {}

    bool has(const std::string& name) const { return values.count(name) != 0; }

    std::string get(const std::string& name,
                    const std::string& fallback = "") const;

    //! A whole number in `min` to `max`; `fallback` when it is not given,
    //! nothing when it is no such number
    std::optional<long> integer(const std::string& name, long fallback,
                                long min, long max) const;

    //! "1", "on", "yes", "true" or "0", "off", "no", "false"
    std::optional<bool> flag(const std::string& name, bool fallback) const;

  private:
    std::map<std::string, std::string> values;
};

//! Gives the result of a command, once, at once or later from the loop
using Done = std::function<void(const Result&)>;

struct Param {
    std::string name;
    std::string help;
    bool required = false;
    bool positional = false; //!< may be given as a word after the name
};

struct CommandSpec {
    std::string name; //!< one or more words, e.g. "wm info"
    std::string help;
    std::vector<Param> params;
    std::function<void(const Args&, Done)> run;
    //! What is wrong with the values of the arguments, "" for nothing; asked
    //! when the command is looked up, so before a script starts
    std::function<std::string(const Args&)> check = nullptr;
};

//! A command that was looked up, ready to run
struct Invocation {
    const CommandSpec* command = nullptr;
    Args args;
};

/**
 * @short The commands of tiny-demo. The window, the command line and the
 * scripts run them, so all of them do the same.
 */
class Registry {
  public:
    void add(CommandSpec command);

    //! The command of a statement with its arguments; nothing with the reason
    //! in `error` for an unknown command or wrong arguments
    std::optional<Invocation> resolve(const Statement& statement,
                                      std::string& error) const;

    /**
     * @short Run a script of one command, for a control of the window.
     *
     * A wrong command gives an `Error` result to `done`.
     */
    void run(const std::string& command, const Done& done) const;

    //! The commands and their parameters, for people
    std::string listing() const;

  private:
    //! in the order in which they were added; all are added before the first
    //! one is looked up, an `Invocation` points into the list
    std::vector<CommandSpec> commands;
};

} // namespace tiny::demo
