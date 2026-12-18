#include "xdg/desktop_entry.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <map>
#include <sstream>
#include <sys/stat.h>

#include "ini.h"

namespace tiny::xdg {

namespace {

// \s \n \t \r \\ of the string values
std::string unescape(std::string_view value)
{
    std::string out;
    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] != '\\' || i + 1 == value.size()) {
            out += value[i];
            continue;
        }
        switch (value[++i]) {
            case 's':
                out += ' ';
                break;
            case 'n':
                out += '\n';
                break;
            case 't':
                out += '\t';
                break;
            case 'r':
                out += '\r';
                break;
            case '\\':
                out += '\\';
                break;
            default:
                out += '\\';
                out += value[i];
                break;
        }
    }
    return out;
}

// Items separated by ';' (a '\;' is a part of the item), empty ones dropped.
std::vector<std::string> split_list(std::string_view value)
{
    std::vector<std::string> items;
    std::string item;
    const auto flush = [&] {
        if (!item.empty()) {
            items.push_back(unescape(item));
        }
        item.clear();
    };

    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] == ';') {
            flush();
        } else if (value[i] == '\\' && i + 1 < value.size()) {
            // an escaped backslash must not escape the next character
            if (value[i + 1] == ';') {
                item += ';';
            } else {
                item += value[i];
                item += value[i + 1];
            }
            ++i;
        } else {
            item += value[i];
        }
    }
    flush();
    return items;
}

// "cs_CZ.UTF-8@euro" -> cs_CZ@euro, cs_CZ, cs@euro, cs (the best one first)
std::vector<std::string> locale_candidates(std::string_view locale)
{
    std::string modifier;
    if (const auto at = locale.find('@'); at != std::string_view::npos) {
        modifier = locale.substr(at);
        locale = locale.substr(0, at);
    }
    locale = locale.substr(0, locale.find('.'));

    const std::string full(locale);
    const std::string lang(locale.substr(0, locale.find('_')));
    std::vector<std::string> out;
    if (lang.empty()) {
        return out;
    }
    if (full != lang) {
        if (!modifier.empty()) {
            out.push_back(full + modifier);
        }
        out.push_back(full);
    }
    if (!modifier.empty()) {
        out.push_back(lang + modifier);
    }
    out.push_back(lang);
    return out;
}

// "cs_CZ.UTF-8@euro" -> "cs_CZ@euro", the encoding never takes part
std::string strip_encoding(std::string_view locale)
{
    const auto dot = locale.find('.');
    if (dot == std::string_view::npos) {
        return std::string(locale);
    }
    const auto at = locale.find('@', dot);
    std::string out(locale.substr(0, dot));
    if (at != std::string_view::npos) {
        out += locale.substr(at);
    }
    return out;
}

// only these keys can have a locale postfix
bool is_localized(std::string_view key)
{
    return key == "Name" || key == "GenericName" || key == "Comment" ||
           key == "Keywords" || key == "Icon";
}

constexpr std::string_view action_group = "Desktop Action ";
constexpr char action_separator = '\x1f'; // can't be in an id of an action

} // namespace

bool DesktopEntry::visible() const
{
    return type == "Application" && !name.empty() && !exec.empty() &&
           !no_display && !hidden;
}

bool DesktopEntry::shown_in(std::string_view desktops) const
{
    // the desktops of the session in their order, the first one that an entry
    // names decides
    const auto names = [](const std::vector<std::string>& list,
                          std::string_view desktop) {
        return std::find(list.begin(), list.end(), desktop) != list.end();
    };
    size_t begin = 0;
    while (begin <= desktops.size()) {
        const size_t end = std::min(desktops.find(':', begin), desktops.size());
        const std::string_view desktop = desktops.substr(begin, end - begin);
        if (!desktop.empty()) {
            if (names(only_show_in, desktop)) {
                return true;
            }
            if (names(not_show_in, desktop)) {
                return false;
            }
        }
        begin = end + 1;
    }
    return only_show_in.empty();
}

DesktopEntry parse_desktop_entry(std::string_view text, std::string_view locale)
{
    const std::vector<std::string> candidates = locale_candidates(locale);

    // the lower the rank, the better; a key without a locale is the worst
    struct Value {
        size_t rank = 0;
        std::string text;
    };
    // the keys of an action are written with the id of the action and
    // `action_separator` before them
    std::map<std::string, Value, std::less<>> values;
    bool in_group = false; // of the entry or of an action
    std::string prefix;    // of the keys of the action

    constexpr std::string_view BOM = "\xEF\xBB\xBF";
    if (text.substr(0, BOM.size()) == BOM) {
        text.remove_prefix(BOM.size());
    }

    while (!text.empty()) {
        const auto end = text.find('\n');
        const std::string_view line = trim(text.substr(0, end));
        text.remove_prefix(end == std::string_view::npos ? text.size()
                                                         : end + 1);
        if (line.empty() || line[0] == '#') {
            continue;
        }
        if (line[0] == '[') {
            const std::string_view group = line.substr(1, line.size() - 2);
            const bool closed = line.back() == ']';
            prefix.clear();
            in_group = closed && group == "Desktop Entry";
            if (closed &&
                group.substr(0, action_group.size()) == action_group) {
                in_group = true;
                prefix = std::string(group.substr(action_group.size())) +
                         action_separator;
            }
            continue;
        }
        const auto equal = line.find('=');
        if (!in_group || equal == std::string_view::npos) {
            continue;
        }

        std::string_view key = trim(line.substr(0, equal));
        const std::string_view value = trim(line.substr(equal + 1));

        size_t rank = candidates.size();
        if (const auto open = key.find('['); open != std::string_view::npos) {
            if (key.back() != ']') {
                continue;
            }
            const std::string loc =
                    strip_encoding(key.substr(open + 1, key.size() - open - 2));
            key = key.substr(0, open);
            const auto found =
                    std::find(candidates.begin(), candidates.end(), loc);
            if (found == candidates.end() || !is_localized(key)) {
                continue;
            }
            rank = static_cast<size_t>(found - candidates.begin());
        }

        const std::string full =
                prefix.empty() ? "" : prefix + std::string(key);
        const std::string_view name = prefix.empty() ? key : full;
        const auto it = values.find(name);
        if (it == values.end()) {
            values.emplace(std::string(name), Value{rank, std::string(value)});
        } else if (rank < it->second.rank) {
            it->second = Value{rank, std::string(value)};
        }
    }

    const auto get = [&](std::string_view key) -> std::string_view {
        const auto it = values.find(key);
        return it == values.end() ? std::string_view() : it->second.text;
    };

    DesktopEntry entry;
    entry.type = unescape(get("Type"));
    entry.name = unescape(get("Name"));
    entry.generic_name = unescape(get("GenericName"));
    entry.comment = unescape(get("Comment"));
    entry.exec = unescape(get("Exec"));
    entry.try_exec = unescape(get("TryExec"));
    entry.path = unescape(get("Path"));
    entry.icon = unescape(get("Icon"));
    entry.startup_wm_class = unescape(get("StartupWMClass"));
    entry.categories = split_list(get("Categories"));
    entry.keywords = split_list(get("Keywords"));
    entry.mime_types = split_list(get("MimeType"));
    entry.terminal = get("Terminal") == "true";
    entry.startup_notify = get("StartupNotify") == "true";
    entry.no_display = get("NoDisplay") == "true";
    entry.hidden = get("Hidden") == "true";
    entry.only_show_in = split_list(get("OnlyShowIn"));
    entry.not_show_in = split_list(get("NotShowIn"));
    entry.autostart_enabled = get("X-GNOME-Autostart-enabled") != "false";
    entry.autostart_condition = unescape(get("AutostartCondition"));
    for (const std::string& id : split_list(get("Actions"))) {
        const auto same = [&id](const DesktopAction& other) {
            return other.id == id;
        };
        if (std::any_of(entry.actions.begin(), entry.actions.end(), same)) {
            continue; // listed twice
        }
        const auto field = [&](const char* key) {
            return unescape(get(id + action_separator + key));
        };
        DesktopAction action{id, field("Name"), field("Exec")};
        if (!action.name.empty() && !action.exec.empty()) {
            entry.actions.push_back(std::move(action));
        }
    }
    return entry;
}

std::optional<DesktopEntry> read_desktop_entry(const std::string& path,
                                               std::string_view locale)
{
    // A directory opens as a file, and reading it is a failure that libstdc++
    // reports as bad() but libc++ (the BSDs) as the end of the file.
    struct stat st = {};
    if (stat(path.c_str(), &st) != 0 || S_ISDIR(st.st_mode)) {
        return std::nullopt;
    }
    std::ifstream file(path);
    if (!file) {
        return std::nullopt;
    }

    std::string content;
    std::array<char, 4096> buffer;
    while (file.read(buffer.data(), buffer.size()) || file.gcount() > 0) {
        content.append(buffer.data(), static_cast<size_t>(file.gcount()));
    }
    if (file.bad()) {
        return std::nullopt; // a directory, an I/O error
    }
    return parse_desktop_entry(content, locale);
}

std::vector<std::string> split_exec(std::string_view exec)
{
    std::vector<std::string> args;
    std::string arg;
    bool in_arg = false;
    bool quoted = false;

    for (size_t i = 0; i < exec.size(); ++i) {
        const char c = exec[i];
        if (quoted) {
            if (c == '"') {
                quoted = false;
            } else if (c == '\\' && i + 1 < exec.size() &&
                       std::string_view("\"`$\\").find(exec[i + 1]) !=
                               std::string_view::npos) {
                arg += exec[++i];
            } else {
                arg += c;
            }
        } else if (c == '"') {
            quoted = true;
            in_arg = true;
        } else if (c == ' ' || c == '\t') {
            if (in_arg) {
                args.push_back(arg);
                arg.clear();
                in_arg = false;
            }
        } else {
            arg += c;
            in_arg = true;
        }
    }

    if (quoted) {
        return {};
    }
    if (in_arg) {
        args.push_back(arg);
    }
    return args;
}

} // namespace tiny::xdg
