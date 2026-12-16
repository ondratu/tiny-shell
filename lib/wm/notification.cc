#include "wm/notification.h"

#include <algorithm>
#include <cctype>

namespace tiny::wm {

namespace {

constexpr std::chrono::milliseconds default_timeout{5000};
constexpr std::chrono::milliseconds shortest{1000};

//! Append the character; false when it does not fit in `limit` bytes
bool put(std::string& out, uint32_t code, size_t limit)
{
    char bytes[4];
    size_t size = 0;
    if (code < 0x80) {
        bytes[size++] = static_cast<char>(code);
    } else if (code < 0x800) {
        bytes[size++] = static_cast<char>(0xC0U | (code >> 6U));
        bytes[size++] = static_cast<char>(0x80U | (code & 0x3FU));
    } else if (code < 0x10000) {
        bytes[size++] = static_cast<char>(0xE0U | (code >> 12U));
        bytes[size++] = static_cast<char>(0x80U | ((code >> 6U) & 0x3FU));
        bytes[size++] = static_cast<char>(0x80U | (code & 0x3FU));
    } else {
        bytes[size++] = static_cast<char>(0xF0U | (code >> 18U));
        bytes[size++] = static_cast<char>(0x80U | ((code >> 12U) & 0x3FU));
        bytes[size++] = static_cast<char>(0x80U | ((code >> 6U) & 0x3FU));
        bytes[size++] = static_cast<char>(0x80U | (code & 0x3FU));
    }
    if (out.size() + size > limit) {
        return false;
    }
    out.append(bytes, size);
    return true;
}

bool valid_code(uint32_t code)
{
    return code != 0 && code <= 0x10FFFF && (code < 0xD800 || code > 0xDFFF);
}

//! The character at `at`, or 0 for a byte that is not a valid UTF-8; `size`
//! is its length in bytes (1 for an invalid one)
uint32_t decode(std::string_view text, size_t at, size_t& size)
{
    const auto byte = [&](size_t i) {
        return static_cast<uint32_t>(static_cast<unsigned char>(text[i]));
    };
    const uint32_t lead = byte(at);
    size = 1;
    if (lead < 0x80) {
        return lead;
    }
    size_t length = 0;
    uint32_t code = 0;
    uint32_t least = 0;
    if (lead >= 0xC2 && lead <= 0xDF) {
        length = 2;
        code = lead & 0x1FU;
        least = 0x80;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
        length = 3;
        code = lead & 0x0FU;
        least = 0x800;
    } else if (lead >= 0xF0 && lead <= 0xF4) {
        length = 4;
        code = lead & 0x07U;
        least = 0x10000;
    } else {
        return 0;
    }
    if (at + length > text.size()) {
        return 0;
    }
    for (size_t i = 1; i < length; ++i) {
        if ((byte(at + i) & 0xC0U) != 0x80U) {
            return 0;
        }
        code = (code << 6U) | (byte(at + i) & 0x3FU);
    }
    if (code < least || !valid_code(code)) {
        return 0;
    }
    size = length;
    return code;
}

//! The character of an entity that starts at `text[at]` (`&`), 0 for none;
//! `size` is its length including the `&` and `;`
uint32_t entity(std::string_view text, size_t at, size_t& size)
{
    const size_t end = text.find(';', at);
    // the longest is `&#x10FFFF;`, `&quot;` and `&apos;` are shorter
    if (end == std::string_view::npos || end - at > 9) {
        return 0;
    }
    const std::string_view name = text.substr(at + 1, end - at - 1);
    size = end - at + 1;
    if (name == "lt") {
        return '<';
    }
    if (name == "gt") {
        return '>';
    }
    if (name == "amp") {
        return '&';
    }
    if (name == "quot") {
        return '"';
    }
    if (name == "apos") {
        return '\'';
    }
    if (name.size() < 2 || name[0] != '#') {
        return 0;
    }
    const bool hex = name[1] == 'x';
    const std::string_view digits = name.substr(hex ? 2 : 1);
    if (digits.empty()) {
        return 0;
    }
    uint32_t code = 0;
    for (const char c : digits) {
        uint32_t digit = 0;
        if (c >= '0' && c <= '9') {
            digit = static_cast<uint32_t>(c - '0');
        } else if (hex && c >= 'a' && c <= 'f') {
            digit = static_cast<uint32_t>(c - 'a' + 10);
        } else if (hex && c >= 'A' && c <= 'F') {
            digit = static_cast<uint32_t>(c - 'A' + 10);
        } else {
            return 0;
        }
        code = code * (hex ? 16 : 10) + digit;
    }
    return valid_code(code) ? code : 0;
}

//! A tag starts with a letter or a slash, `a < b` has none
bool starts_tag(std::string_view text, size_t at)
{
    if (at + 1 >= text.size()) {
        return false;
    }
    const char next = text[at + 1];
    return (next >= 'a' && next <= 'z') || (next >= 'A' && next <= 'Z') ||
           next == '/';
}

} // namespace

std::string clean_text(std::string_view text, size_t limit, bool markup,
                       bool single_line)
{
    std::string out;
    out.reserve(std::min(text.size(), limit));
    size_t at = 0;
    while (at < text.size()) {
        uint32_t code = 0;
        size_t size = 1;
        if (markup && text[at] == '<' && starts_tag(text, at)) {
            const size_t close = text.find('>', at);
            if (close == std::string_view::npos) {
                break; // the rest is the inside of a tag that never ends
            }
            at = close + 1;
            continue;
        }
        if (markup && text[at] == '&') {
            code = entity(text, at, size);
            if (code == 0) {
                size = 1;
                code = '&';
            }
        } else {
            code = decode(text, at, size);
        }
        at += size;
        if (code == 0) {
            continue; // not UTF-8, or NUL
        }
        if (code == '\t' || (code == '\n' && single_line)) {
            code = ' ';
        } else if ((code < 0x20 && code != '\n') || code == 0x7F ||
                   (code >= 0x80 && code <= 0x9F) ||
                   (code >= 0x202A && code <= 0x202E) ||
                   (code >= 0x2066 && code <= 0x2069)) {
            // a control character, or one that turns the text around so
            // "invoice\u202Efdp.exe" reads as something else
            continue;
        }
        if (!put(out, code, limit)) {
            break;
        }
    }
    return out;
}

std::chrono::milliseconds notification_timeout(int64_t asked, Urgency urgency)
{
    if (urgency == Urgency::Critical || asked == 0) {
        return std::chrono::milliseconds(0);
    }
    if (asked < 0) {
        return default_timeout;
    }
    const auto longest = notification_limit::longest.count();
    return std::chrono::milliseconds(
            std::clamp<int64_t>(asked, shortest.count(), longest));
}

namespace {

bool same_name(std::string_view a, std::string_view b)
{
    return !a.empty() &&
           std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](char x, char y) {
                          return std::tolower(static_cast<unsigned char>(x)) ==
                                 std::tolower(static_cast<unsigned char>(y));
                      });
}

} // namespace

std::string_view without_desktop_suffix(std::string_view name)
{
    constexpr std::string_view suffix = ".desktop";
    if (name.size() > suffix.size() &&
        name.substr(name.size() - suffix.size()) == suffix) {
        name.remove_suffix(suffix.size());
    }
    return name;
}

bool of_application(std::string_view name, std::string_view app_id,
                    std::string_view wm_class, std::string_view wm_instance)
{
    name = without_desktop_suffix(name);
    return same_name(name, without_desktop_suffix(app_id)) ||
           same_name(name, wm_class) || same_name(name, wm_instance);
}

std::vector<std::string> Notification::application_names() const
{
    std::vector<std::string> rv;
    // both are what the program says about itself: the match is trust-based,
    // and the worst a lie does is a click that raises another program
    for (const std::string* name : {&desktop_entry, &app_name}) {
        if (!name->empty()) {
            rv.push_back(*name);
        }
    }
    return rv;
}

bool Notification::is_of_application(std::string_view app_id,
                                     std::string_view wm_class,
                                     std::string_view wm_instance) const
{
    const auto names = application_names();
    return std::any_of(
            names.begin(), names.end(), [&](const std::string& name) {
                return of_application(name, app_id, wm_class, wm_instance);
            });
}

std::string
notification_age_text(std::chrono::system_clock::time_point received,
                      std::chrono::system_clock::time_point now)
{
    using namespace std::chrono;
    if (received == system_clock::time_point{}) {
        return {};
    }
    const auto age = now - received;
    if (age < minutes(1)) { // also a time in the future (the clock was set)
        return "now";
    }
    if (age < hours(1)) {
        return std::to_string(duration_cast<minutes>(age).count()) + " min ago";
    }
    if (age < hours(24)) {
        return std::to_string(duration_cast<hours>(age).count()) + " h ago";
    }
    return std::to_string(duration_cast<hours>(age).count() / 24) + " d ago";
}

} // namespace tiny::wm
