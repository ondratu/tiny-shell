#include "dbus/message.h"

#include <algorithm>

namespace tiny::dbus {

namespace {

//! The limit of the names of the specification
constexpr size_t max_name = 255;

bool is_letter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool is_digit(char c)
{
    return c >= '0' && c <= '9';
}

//! Elements separated by dots, at least two of them
bool dotted(std::string_view name, bool hyphen, bool leading_digit)
{
    int elements = 0;
    bool start = true;
    for (const char c : name) {
        if (c == '.') {
            if (start) {
                return false;
            }
            start = true;
            continue;
        }
        const bool letter = is_letter(c) || (hyphen && c == '-');
        if (!letter && !is_digit(c)) {
            return false;
        }
        if (start) {
            if (!letter && !leading_digit) {
                return false;
            }
            ++elements;
            start = false;
        }
    }
    return !start && elements >= 2;
}

//! A value in a match rule, between apostrophes
std::string quoted(const std::string& value)
{
    std::string rv = "'";
    for (const char c : value) {
        if (c == '\'') {
            rv += "'\\''"; // end, an escaped apostrophe, start again
        } else {
            rv += c;
        }
    }
    return rv + "'";
}

} // namespace

Message Message::call(std::string destination, std::string path,
                      std::string interface, std::string member,
                      std::vector<Value> args)
{
    Message rv;
    rv.type = Type::Call;
    rv.destination = std::move(destination);
    rv.path = std::move(path);
    rv.interface = std::move(interface);
    rv.member = std::move(member);
    rv.args = std::move(args);
    return rv;
}

Message Message::signal(std::string path, std::string interface,
                        std::string member, std::vector<Value> args)
{
    Message rv;
    rv.type = Type::Signal;
    rv.path = std::move(path);
    rv.interface = std::move(interface);
    rv.member = std::move(member);
    rv.args = std::move(args);
    return rv;
}

Message Message::reply_to(const Message& call, std::vector<Value> args)
{
    Message rv;
    rv.type = Type::Return;
    rv.destination = call.sender;
    rv.reply_serial = call.serial;
    rv.args = std::move(args);
    return rv;
}

Message Message::error_to(const Message& call, std::string name,
                          const std::string& text)
{
    Message rv = reply_to(call, {Value::string(text)});
    rv.type = Type::Error;
    rv.error_name = std::move(name);
    return rv;
}

const Value& Message::arg(size_t index) const
{
    static const Value invalid;
    return index < args.size() ? args[index].unwrapped() : invalid;
}

std::string Message::error_text() const
{
    const std::string& text = arg(0).as_string();
    return text.empty() ? error_name : text;
}

Message request_name_call(const std::string& name)
{
    constexpr uint32_t do_not_queue = 4;
    return Message::call("org.freedesktop.DBus", "/org/freedesktop/DBus",
                         "org.freedesktop.DBus", "RequestName",
                         {Value::string(name), Value::uint32(do_not_queue)});
}

bool name_granted(const Message& reply)
{
    constexpr uint64_t primary_owner = 1;
    constexpr uint64_t already_owner = 4;
    const uint64_t result = reply.arg(0).as_uint();
    return reply.type == Message::Type::Return &&
           (result == primary_owner || result == already_owner);
}

bool valid_bus_name(std::string_view name)
{
    if (name.empty() || name.size() > max_name) {
        return false;
    }
    if (name.front() == ':') { // a unique name: elements may start with digits
        return dotted(name.substr(1), true, true);
    }
    return dotted(name, true, false);
}

bool valid_object_path(std::string_view path)
{
    if (path.empty() || path.front() != '/') {
        return false;
    }
    if (path.size() == 1) {
        return true;
    }
    bool start = false;
    for (const char c : path) {
        if (c == '/') {
            if (start) {
                return false;
            }
            start = true;
        } else if (is_letter(c) || is_digit(c)) {
            start = false;
        } else {
            return false;
        }
    }
    return !start;
}

bool valid_interface(std::string_view name)
{
    return name.size() <= max_name && dotted(name, false, false);
}

bool valid_member(std::string_view name)
{
    return !name.empty() && name.size() <= max_name &&
           !is_digit(name.front()) &&
           std::all_of(name.begin(), name.end(),
                       [](char c) { return is_letter(c) || is_digit(c); });
}

std::string match_rule(const Match& match)
{
    std::string rv = "type='signal'";
    const auto add = [&rv](const char* key, const std::string& value) {
        if (!value.empty()) {
            rv += std::string(",") + key + "=" + quoted(value);
        }
    };
    add("sender", match.sender);
    add("path", match.path);
    add("interface", match.interface);
    add("member", match.member);
    add("arg0", match.arg0);
    return rv;
}

bool matches(const Match& match, const Message& signal)
{
    const auto fits = [](const std::string& wanted, const std::string& value) {
        return wanted.empty() || wanted == value;
    };
    return fits(match.path, signal.path) &&
           fits(match.interface, signal.interface) &&
           fits(match.member, signal.member) &&
           fits(match.arg0, signal.arg(0).as_string());
}

} // namespace tiny::dbus
