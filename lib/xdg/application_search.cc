#include "xdg/application_search.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <tuple>

#include "xdg/desktop_entry.h"

namespace tiny::xdg {

namespace {

// Latin-1 letters U+00C0..U+00FF and U+0100..U+017F without accents ('?' keeps
// the character: the signs of multiplication and division)
const char LATIN_1[] = "aaaaaaaceeeeiiiidnooooo?ouuuuyts"
                       "aaaaaaaceeeeiiiidnooooo?ouuuuyty";
const char LATIN_A[] = "aaaaaaccccccccdd"
                       "ddeeeeeeeeeegggg"
                       "gggghhhhiiiiiiii"
                       "iiiijjkkklllllll"
                       "lllnnnnnnnnnoooo"
                       "oooorrrrrrssssss"
                       "ssttttttuuuuuuuu"
                       "uuuuwwyyyzzzzzzs";

// The length of a UTF-8 sequence starting at text[i] (1 for a broken one) and
// its code point.
std::pair<size_t, uint32_t> decode(std::string_view text, size_t i)
{
    const auto lead = static_cast<unsigned char>(text[i]);
    size_t length = 1;
    uint32_t code = lead;
    uint32_t least = 0; // the smallest code point of the length
    if (lead >= 0xC2 && lead < 0xE0) {
        length = 2;
        code = lead & 0x1FU;
        least = 0x80;
    } else if (lead >= 0xE0 && lead < 0xF0) {
        length = 3;
        code = lead & 0x0FU;
        least = 0x800;
    } else if (lead >= 0xF0 && lead < 0xF5) {
        length = 4;
        code = lead & 0x07U;
        least = 0x10000;
    }
    if (length == 1 || i + length > text.size()) {
        return {1, lead};
    }
    for (size_t k = 1; k < length; ++k) {
        const auto next = static_cast<unsigned char>(text[i + k]);
        if ((next & 0xC0U) != 0x80U) {
            return {1, lead};
        }
        code = (code << 6U) | (next & 0x3FU);
    }
    if (code < least || code > 0x10FFFF) { // overlong or too big
        return {1, lead};
    }
    return {length, code};
}

void encode(std::string& out, uint32_t code)
{
    if (code < 0x80) {
        out += static_cast<char>(code);
    } else if (code < 0x800) {
        out += static_cast<char>(0xC0U | (code >> 6U));
        out += static_cast<char>(0x80U | (code & 0x3FU));
    } else if (code < 0x10000) {
        out += static_cast<char>(0xE0U | (code >> 12U));
        out += static_cast<char>(0x80U | ((code >> 6U) & 0x3FU));
        out += static_cast<char>(0x80U | (code & 0x3FU));
    } else {
        out += static_cast<char>(0xF0U | (code >> 18U));
        out += static_cast<char>(0x80U | ((code >> 12U) & 0x3FU));
        out += static_cast<char>(0x80U | ((code >> 6U) & 0x3FU));
        out += static_cast<char>(0x80U | (code & 0x3FU));
    }
}

char lower_ascii(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool is_word_char(char c)
{
    // bytes of UTF-8 letters belong to a word, the ASCII signs separate
    return static_cast<unsigned char>(c) >= 0x80 || (c >= '0' && c <= '9') ||
           (lower_ascii(c) >= 'a' && c <= 'z');
}

bool is_blank(char c)
{
    return c == ' ' || (c >= '\t' && c <= '\r');
}

// 0 for a word at a start of a word of the text, 1 for a word elsewhere
std::optional<int> match_kind(const std::string& text, const std::string& word)
{
    std::optional<int> kind;
    for (size_t at = text.find(word); at != std::string::npos;
         at = text.find(word, at + 1)) {
        if (at == 0 || !is_word_char(text[at - 1])) {
            return 0;
        }
        kind = 1;
    }
    return kind;
}

enum Field : int { NAME, GENERIC_NAME, KEYWORDS, EXEC, FIELDS };

using Args = std::vector<std::string>;

std::string base_name(const std::string& path)
{
    return path.substr(path.rfind('/') + 1);
}

bool is_assignment(const std::string& arg)
{
    const size_t equals = arg.find('=');
    return equals != std::string::npos && equals > 0 && arg.find('/') > equals;
}

bool is_one_of(const std::string& word,
               std::initializer_list<std::string_view> list)
{
    return std::find(list.begin(), list.end(), word) != list.end();
}

// The simple commands of a line of the shell: its words (the quotes removed),
// split at ; & | and new lines, without the redirections. Nothing when a quote
// is not closed.
std::vector<Args> shell_commands(const std::string& line)
{
    std::vector<Args> commands(1);
    std::string word;
    bool in_word = false;
    char quote = 0;
    bool target = false; // the next word is the file of a redirection
    const auto end_word = [&] {
        if (in_word) {
            if (!target) {
                commands.back().push_back(word);
            }
            word.clear();
            in_word = false;
            target = false;
        }
    };
    for (size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (c == '\\' && quote != '\'' && i + 1 < line.size()) {
            word += line[++i];
            in_word = true;
        } else if (quote != 0) {
            if (c == quote) {
                quote = 0;
            } else {
                word += c;
            }
        } else if (c == '\'' || c == '"') {
            quote = c;
            in_word = true;
        } else if (c == ' ' || c == '\t') {
            end_word();
        } else if (c == '<' || c == '>') {
            if (word.find_first_not_of("0123456789") == std::string::npos) {
                word.clear(); // the number of a file descriptor
                in_word = false;
            }
            end_word();
            while (i + 1 < line.size() &&
                   std::string_view("<>&|").find(line[i + 1]) !=
                           std::string_view::npos) {
                ++i;
            }
            target = true;
        } else if (c == ';' || c == '&' || c == '|' || c == '\n') {
            end_word();
            if (!commands.back().empty()) {
                commands.emplace_back();
            }
        } else {
            word += c;
            in_word = true;
        }
    }
    if (quote != 0) {
        return {};
    }
    end_word();
    return commands;
}

// What `env [options] [NAME=value]... program` runs, from args[at]; empty when
// there is no program
Args env_command(Args args, size_t at)
{
    while (at < args.size()) {
        const std::string arg = args[at];
        std::string option;
        std::string value;
        if (arg.compare(0, 2, "--") == 0) {
            const size_t equals = arg.find('=');
            option = arg.substr(0, equals);
            if (equals != std::string::npos) {
                value = arg.substr(equals + 1);
            } else if (is_one_of(option, {"--unset", "--chdir", "--argv0",
                                          "--split-string"}) &&
                       at + 1 < args.size()) {
                value = args[++at];
            }
        } else if (arg.size() > 1 && arg[0] == '-') {
            // short options in a group, the first with a value ends it
            const size_t taking = arg.find_first_of("uCaPS", 1);
            if (taking != std::string::npos) {
                option = std::string("-") + arg[taking];
                value = arg.substr(taking + 1);
                if (value.empty() && at + 1 < args.size()) {
                    value = args[++at];
                }
            }
        } else if (arg != "-" && !is_assignment(arg)) {
            break;
        }
        ++at;
        if (option == "-S" || option == "--split-string") {
            // its words are read as arguments of env in its place
            const auto commands = shell_commands(value);
            if (!commands.empty()) {
                Args spliced = commands.front();
                spliced.insert(spliced.end(),
                               args.begin() + static_cast<std::ptrdiff_t>(at),
                               args.end());
                args = std::move(spliced);
                at = 0;
            }
        }
    }
    at = std::min(at, args.size());
    return {args.begin() + static_cast<std::ptrdiff_t>(at), args.end()};
}

// What `flatpak run` starts: the program of --command, else the application,
// the last part of its id
std::string flatpak_application(const Args& args, size_t at)
{
    while (at < args.size() && args[at] != "run") {
        ++at;
    }
    std::string command;
    for (++at; at < args.size(); ++at) {
        const std::string& arg = args[at];
        if (arg.compare(0, 10, "--command=") == 0) {
            command = base_name(arg.substr(10));
        } else if (is_one_of(arg, {"--command", "--branch", "--arch",
                                   "--runtime", "--runtime-version", "--cwd",
                                   "--env", "--filesystem", "--share",
                                   "--socket", "--device"})) {
            ++at; // with a value of its own
            if (arg == "--command" && at < args.size()) {
                command = base_name(args[at]);
            }
        } else if (!arg.empty() && arg[0] != '-' && arg[0] != '%' &&
                   arg[0] != '@') {
            return command.empty() ? arg.substr(arg.rfind('.') + 1) : command;
        }
    }
    return {};
}

// The script of `sh -c script` (also -lc and the like) from args[at], the
// shell; `exec` is the whole line that the arguments come from
std::string shell_script(const std::string& exec, const Args& args, size_t at)
{
    if (at + 2 >= args.size() || args[at + 1].size() < 2 ||
        args[at + 1][0] != '-' || args[at + 1][1] == '-' ||
        args[at + 1].back() != 'c') {
        return {};
    }
    const std::string& script = args[at + 2];
    if (script.empty() || script[0] != '\'') {
        return script;
    }
    // Exec knows no single quotes, but files use them: the line is read again,
    // as the shell would, from the quote that follows the option
    const size_t option = exec.find(args[at + 1]);
    const size_t quote =
            option == std::string::npos ? option : exec.find('\'', option);
    if (quote == std::string::npos) {
        return {};
    }
    const auto commands = shell_commands(exec.substr(quote));
    return commands.empty() || commands[0].empty() ? std::string()
                                                   : commands[0][0];
}

// The words of the first program that a script of the shell runs, after the
// commands that only prepare it; empty when it cannot be told
Args script_command(const std::string& script)
{
    for (const Args& command : shell_commands(script)) {
        size_t at = 0;
        while (at < command.size() && is_assignment(command[at])) {
            ++at;
        }
        if (at < command.size() && command[at] == "exec") {
            // its options, -a has a value
            for (++at; at < command.size() && !command[at].empty() &&
                       command[at][0] == '-';
                 ++at) {
                if (command[at].back() == 'a') {
                    ++at;
                }
            }
        }
        if (at >= command.size() ||
            is_one_of(command[at],
                      {"cd", "echo", "export", "mkdir", "set", "sleep", "true",
                       "ulimit", "umask", "unset"})) {
            continue;
        }
        const std::string& first = command[at];
        if (is_one_of(first, {"if", "test", "[", "[[", "for", "while", "until",
                              "case", "{", "!", ".", "source", "eval"}) ||
            first.empty() || first[0] == '(' || base_name(first)[0] == '$') {
            return {};
        }
        return {command.begin() + static_cast<std::ptrdiff_t>(at),
                command.end()};
    }
    return {};
}

// The name of the program of Exec. The wrappers are looked through, one that
// wraps nothing that can be told is the program itself.
std::string program_name(const std::string& exec)
{
    Args args = split_exec(exec);
    std::string name;
    // a field code is no program; every turn leaves less to look through
    while (!args.empty() && !args[0].empty() && args[0][0] != '%') {
        name = base_name(args[0]);
        if (name == "env") {
            args = env_command(std::move(args), 1);
        } else if (name == "sh" || name == "bash") {
            args = script_command(shell_script(exec, args, 0));
        } else if (name == "flatpak") {
            const std::string application = flatpak_application(args, 1);
            return application.empty() ? name : application;
        } else {
            break;
        }
    }
    return name;
}

// The worst of the best matches of the words, lower is better; -1 for no match
int rank_application(const Application& app,
                     const std::vector<std::string>& words)
{
    const std::string texts[] = {fold_text(app.entry.name),
                                 fold_text(app.entry.generic_name),
                                 {},
                                 fold_text(program_name(app.entry.exec))};
    std::vector<std::string> keywords;
    keywords.reserve(app.entry.keywords.size());
    for (const auto& keyword : app.entry.keywords) {
        keywords.push_back(fold_text(keyword));
    }

    int worst = 0;
    for (const auto& word : words) {
        std::optional<int> best;
        const auto consider = [&](const std::string& text, int field) {
            if (const auto kind = match_kind(text, word)) {
                const int rank = *kind * FIELDS + field;
                best = best ? std::min(*best, rank) : rank;
            }
        };
        for (int field = 0; field < FIELDS; ++field) {
            if (field == KEYWORDS) {
                for (const auto& keyword : keywords) {
                    consider(keyword, field);
                }
            } else {
                consider(texts[field], field);
            }
        }
        if (!best) {
            return -1;
        }
        worst = std::max(worst, *best);
    }
    return worst;
}

} // namespace

std::string fold_text(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size();) {
        const auto [length, code] = decode(text, i);
        if (length == 1) {
            out += lower_ascii(text[i]);
        } else if (code >= 0x300 && code < 0x370) {
            // a combining accent
        } else if (code >= 0xC0 && code < 0x100 &&
                   LATIN_1[code - 0xC0] != '?') {
            if (code == 0xC6 || code == 0xE6) {
                out += "ae";
            } else if (code == 0xDF) {
                out += "ss";
            } else {
                out += LATIN_1[code - 0xC0];
            }
        } else if (code == 0x132 || code == 0x133) {
            out += "ij";
        } else if (code == 0x152 || code == 0x153) {
            out += "oe";
        } else if (code >= 0x100 && code < 0x180) {
            out += LATIN_A[code - 0x100];
        } else if (code == 0xA0 || code == 0xB7 ||
                   (code >= 0x2000 && code < 0x2070)) {
            out += ' '; // no-break space, middle dot, dashes and quotes
        } else if (code >= 0x410 && code < 0x430) {
            encode(out, code + 0x20);
        } else if (code >= 0x400 && code < 0x410) {
            encode(out, code + 0x50);
        } else {
            encode(out, code);
        }
        i += length;
    }
    return out;
}

std::vector<size_t> search_applications(const std::vector<Application>& apps,
                                        std::string_view query,
                                        const std::vector<std::string>& recent)
{
    std::vector<std::string> words;
    std::string word;
    for (const char c : fold_text(query) + ' ') {
        if (!is_blank(c)) {
            word += c;
        } else if (!word.empty()) {
            words.push_back(std::move(word));
            word.clear();
        }
    }

    // rank, position among the recent, index
    std::vector<std::tuple<int, size_t, size_t>> found;
    for (size_t i = 0; i < apps.size(); ++i) {
        const int rank = rank_application(apps[i], words);
        if (rank < 0) {
            continue;
        }
        const auto it = std::find(recent.begin(), recent.end(), apps[i].id);
        found.emplace_back(rank, static_cast<size_t>(it - recent.begin()), i);
    }
    std::sort(found.begin(), found.end());

    std::vector<size_t> result;
    result.reserve(found.size());
    for (const auto& item : found) {
        result.push_back(std::get<2>(item));
    }
    return result;
}

size_t find_application_of_window(const std::vector<Application>& apps,
                                  std::string_view instance,
                                  std::string_view class_name)
{
    const std::string names[] = {fold_text(instance), fold_text(class_name)};
    const auto is_name = [&names](const std::string& text) {
        const std::string folded = fold_text(text);
        return !folded.empty() && (folded == names[0] || folded == names[1]);
    };
    const auto find = [&apps](const auto& matches) {
        const auto it = std::find_if(apps.begin(), apps.end(), matches);
        return static_cast<size_t>(it - apps.begin());
    };

    size_t found = find([&](const Application& app) {
        return is_name(app.entry.startup_wm_class);
    });
    if (found == apps.size()) {
        found = find([&](const Application& app) {
            std::string id = app.id;
            const size_t suffix = id.rfind(".desktop");
            if (suffix != std::string::npos) {
                id.resize(suffix);
            }
            return is_name(id) || is_name(id.substr(id.rfind('.') + 1));
        });
    }
    if (found == apps.size()) {
        found = find([&](const Application& app) {
            return is_name(program_name(app.entry.exec));
        });
    }
    return found;
}

} // namespace tiny::xdg
