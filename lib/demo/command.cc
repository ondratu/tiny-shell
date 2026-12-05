#include "demo/command.h"

#include <algorithm>

namespace tiny::demo {

namespace {

bool valid_key(const std::string& key)
{
    return !key.empty() && std::all_of(key.begin(), key.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' ||
               c == '-';
    });
}

//! Reads a script, one word after the other
class Reader {
  public:
    Reader(std::string_view script_arg, std::vector<Statement>& out_arg,
           std::string& error_arg):
        script(script_arg), out(out_arg), error(error_arg)
    {}

    bool read()
    {
        while (at < script.size()) {
            const char c = script[at];
            if (c == ' ' || c == '\t' || c == '\r') {
                ++at;
            } else if (c == '\n' || c == ';') {
                finish();
                line += c == '\n';
                ++at;
            } else if (c == '#') {
                while (at < script.size() && script[at] != '\n') {
                    ++at;
                }
            } else if (!continues() && !word()) {
                return false;
            }
        }
        finish();
        return true;
    }

  private:
    bool fail(const std::string& what)
    {
        error = "line " + std::to_string(line) + ": " + what;
        return false;
    }

    void finish()
    {
        if (!current.words.empty()) {
            out.push_back(std::move(current));
        }
        current = {};
    }

    //! The word at `at`, with the quotes taken away
    bool word()
    {
        std::string text;
        std::string key;
        bool has_key = false;
        while (at < script.size()) {
            const char c = script[at];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ';') {
                break;
            }
            if (c == '"' || c == '\'') {
                if (!quoted(c, text)) {
                    return false;
                }
                continue;
            }
            if (continues()) {
                continue;
            }
            if (c == '\\' && at + 1 < script.size()) {
                text += script[at + 1];
                at += 2;
                continue;
            }
            // only a `=` outside of quotes makes an argument
            if (c == '=' && !has_key) {
                has_key = true;
                key = std::move(text);
                text.clear();
            } else {
                text += c;
            }
            ++at;
        }
        return add(has_key, key, std::move(text));
    }

    //! Skip a `\` at the end of a line: the command goes on in the next one
    bool continues()
    {
        const std::string_view rest = script.substr(at);
        size_t length = 0;
        if (rest.substr(0, 2) == "\\\n") {
            length = 2;
        } else if (rest.substr(0, 3) == "\\\r\n") {
            length = 3;
        }
        at += length;
        line += length != 0;
        return length != 0;
    }

    bool quoted(char quote, std::string& text)
    {
        for (++at; at < script.size(); ++at) {
            const char c = script[at];
            if (c == quote) {
                ++at;
                return true;
            }
            if (c == '\\' && quote == '"' && at + 1 < script.size()) {
                const char next = script[at + 1];
                if (next == '"' || next == '\\' || next == 'n') {
                    text += next == 'n' ? '\n' : next;
                    ++at;
                    continue;
                }
            }
            line += c == '\n';
            text += c;
        }
        return fail("a quote is not closed");
    }

    bool add(bool is_argument, const std::string& key, std::string text)
    {
        if (current.words.empty()) {
            if (is_argument) {
                return fail("a command starts with its name");
            }
            current.line = line;
        }
        if (!is_argument) {
            if (!current.args.empty()) {
                return fail("'" + text + "' after the arguments");
            }
            current.words.push_back(std::move(text));
            return true;
        }
        if (!valid_key(key)) {
            return fail("'" + key + "' is no name of an argument");
        }
        const bool again = std::any_of(
                current.args.begin(), current.args.end(),
                [&key](const auto& arg) { return arg.first == key; });
        if (again) {
            return fail("'" + key + "' is given twice");
        }
        current.args.emplace_back(key, std::move(text));
        return true;
    }

    std::string_view script;
    std::vector<Statement>& out;
    std::string& error;
    Statement current;
    size_t at = 0;
    int line = 1;
};

} // namespace

bool parse_script(std::string_view script, std::vector<Statement>& out,
                  std::string& error)
{
    out.clear();
    return Reader(script, out, error).read();
}

} // namespace tiny::demo
