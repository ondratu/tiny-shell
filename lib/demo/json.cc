#include "demo/json.h"

#include <cstdio>

namespace tiny::demo {

namespace {

//! The length of the UTF-8 character that starts at `at`, 0 when it is none
size_t utf8_length(std::string_view text, size_t at)
{
    const auto byte = [&text](size_t i) {
        return static_cast<unsigned char>(text[i]);
    };
    const unsigned first = byte(at);
    if (first < 0x80) {
        return 1;
    }
    size_t length = 0;
    // the range of the second byte keeps out overlong forms, surrogates and
    // what is above U+10FFFF (RFC 3629)
    unsigned low = 0x80;
    unsigned high = 0xBF;
    if (first >= 0xC2 && first <= 0xDF) {
        length = 2;
    } else if (first >= 0xE0 && first <= 0xEF) {
        length = 3;
        low = first == 0xE0 ? 0xA0 : low;
        high = first == 0xED ? 0x9F : high;
    } else if (first >= 0xF0 && first <= 0xF4) {
        length = 4;
        low = first == 0xF0 ? 0x90 : low;
        high = first == 0xF4 ? 0x8F : high;
    }
    if (length == 0 || at + length > text.size() || byte(at + 1) < low ||
        byte(at + 1) > high) {
        return 0;
    }
    for (size_t i = at + 2; i < at + length; ++i) {
        if ((byte(i) & 0xC0) != 0x80) {
            return 0;
        }
    }
    return length;
}

} // namespace

std::string json_string(std::string_view text)
{
    std::string out = "\"";
    for (size_t i = 0; i < text.size();) {
        const char c = text[i];
        const size_t length = utf8_length(text, i);
        if (length == 0) {
            out += "\xEF\xBF\xBD";
            ++i;
            continue;
        }
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (c == '\n') {
            out += "\\n";
        } else if (c == '\t') {
            out += "\\t";
        } else if (static_cast<unsigned char>(c) < 0x20) {
            char code[8];
            std::snprintf(code, sizeof(code), "\\u%04x",
                          static_cast<unsigned char>(c));
            out += code;
        } else {
            out.append(text.substr(i, length));
        }
        i += length;
    }
    return out + '"';
}

Json Json::strings(const std::vector<std::string>& items)
{
    Json rv = array();
    for (const std::string& item : items) {
        rv.push(item);
    }
    return rv;
}

Json& Json::set(const std::string& key, Json value)
{
    for (size_t i = 0; i < keys.size(); ++i) {
        if (keys[i] == key) {
            values[i] = std::move(value);
            return *this;
        }
    }
    keys.push_back(key);
    values.push_back(std::move(value));
    return *this;
}

Json& Json::push(Json value)
{
    values.push_back(std::move(value));
    return *this;
}

std::string Json::dump() const
{
    std::string out;
    write(out);
    return out;
}

// an array and an object hold values, so writing calls itself; the values are
// built by the program, their depth is small
// NOLINTNEXTLINE(misc-no-recursion)
void Json::write(std::string& out) const
{
    switch (kind) {
        case Kind::Null:
            out += "null";
            break;
        case Kind::Boolean:
            out += boolean ? "true" : "false";
            break;
        case Kind::Number:
            out += std::to_string(number);
            break;
        case Kind::String:
            out += json_string(text);
            break;
        case Kind::Array:
        case Kind::Object: {
            const bool named = kind == Kind::Object;
            out += named ? '{' : '[';
            for (size_t i = 0; i < values.size(); ++i) {
                if (i != 0) {
                    out += ',';
                }
                if (named) {
                    out += json_string(keys[i]);
                    out += ':';
                }
                values[i].write(out);
            }
            out += named ? '}' : ']';
            break;
        }
    }
}

} // namespace tiny::demo
