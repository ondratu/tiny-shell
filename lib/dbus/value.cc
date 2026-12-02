#include "dbus/value.h"

#include <fcntl.h>
#include <unistd.h>

#include <limits>

namespace tiny::dbus {

namespace {

const std::string& no_text()
{
    static const std::string empty;
    return empty;
}

const Value& no_value()
{
    static const Value invalid;
    return invalid;
}

bool is_signed(char code)
{
    return code == 'n' || code == 'i' || code == 'x';
}

bool is_unsigned(char code)
{
    return code == 'y' || code == 'q' || code == 'u' || code == 't';
}

} // namespace

Descriptor::Descriptor(int fd_arg): fd(fd_arg)
{
    if (fd >= 0) {
        const int flags = fcntl(fd, F_GETFD);
        if (flags >= 0) {
            fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
        }
    }
}

Descriptor::~Descriptor()
{
    if (fd >= 0) {
        close(fd);
    }
}

Value Value::number(char code, uint64_t value)
{
    Value rv;
    rv.code = code;
    rv.integer = value;
    return rv;
}

Value Value::text_of(char code, std::string value)
{
    Value rv;
    rv.code = code;
    rv.text = std::move(value);
    return rv;
}

Value Value::container(char code, std::vector<Value> items)
{
    Value rv;
    rv.code = code;
    rv.children = std::make_shared<const std::vector<Value>>(std::move(items));
    return rv;
}

const std::vector<Value>& Value::items() const
{
    static const std::vector<Value> none;
    return children ? *children : none;
}

Value Value::boolean(bool value)
{
    return number('b', value ? 1 : 0);
}

Value Value::byte(uint8_t value)
{
    return number('y', value);
}

Value Value::int16(int16_t value)
{
    return number('n', static_cast<uint64_t>(static_cast<int64_t>(value)));
}

Value Value::uint16(uint16_t value)
{
    return number('q', value);
}

Value Value::int32(int32_t value)
{
    return number('i', static_cast<uint64_t>(static_cast<int64_t>(value)));
}

Value Value::uint32(uint32_t value)
{
    return number('u', value);
}

Value Value::int64(int64_t value)
{
    return number('x', static_cast<uint64_t>(value));
}

Value Value::uint64(uint64_t value)
{
    return number('t', value);
}

Value Value::real(double value)
{
    Value rv;
    rv.code = 'd';
    rv.fraction = value;
    return rv;
}

Value Value::string(std::string value)
{
    return text_of('s', std::move(value));
}

Value Value::object_path(std::string value)
{
    return text_of('o', std::move(value));
}

Value Value::signature_of(std::string value)
{
    return text_of('g', std::move(value));
}

Value Value::descriptor(std::shared_ptr<const Descriptor> value)
{
    Value rv;
    rv.code = 'h';
    rv.handle = std::move(value);
    return rv;
}

Value Value::bytes(std::string data)
{
    Value rv = text_of('a', std::move(data));
    rv.item_type = "y";
    return rv;
}

Value Value::array(std::string element, std::vector<Value> items)
{
    if (element == "y") {
        std::string data;
        data.reserve(items.size());
        for (const Value& item : items) {
            data.push_back(static_cast<char>(item.as_uint()));
        }
        return bytes(std::move(data));
    }
    Value rv = container('a', std::move(items));
    rv.item_type = std::move(element);
    return rv;
}

Value Value::strings(const std::vector<std::string>& items)
{
    std::vector<Value> values;
    values.reserve(items.size());
    for (const std::string& item : items) {
        values.push_back(string(item));
    }
    return array("s", std::move(values));
}

Value Value::structure(std::vector<Value> members)
{
    return container('(', std::move(members));
}

Value Value::entry(Value key, Value value)
{
    std::vector<Value> pair;
    pair.reserve(2);
    pair.push_back(std::move(key));
    pair.push_back(std::move(value));
    return container('{', std::move(pair));
}

Value Value::variant(Value value)
{
    std::vector<Value> one;
    one.push_back(std::move(value));
    return container('v', std::move(one));
}

Value Value::dictionary(std::vector<std::pair<std::string, Value>> items)
{
    std::vector<Value> entries;
    entries.reserve(items.size());
    for (auto& item : items) {
        entries.push_back(entry(string(std::move(item.first)),
                                variant(std::move(item.second))));
    }
    return array("{sv}", std::move(entries));
}

// a value of a container holds values: the readers of them call themselves
// NOLINTNEXTLINE(misc-no-recursion)
std::string Value::signature() const
{
    switch (code) {
        case 0:
            return {};
        case 'a':
            return "a" + item_type;
        case '(':
        case '{': {
            std::string rv(1, code);
            for (const Value& child : items()) {
                rv += child.signature();
            }
            rv += code == '(' ? ')' : '}';
            return rv;
        }
        default:
            return {code};
    }
}

const std::string& Value::element() const
{
    return code == 'a' ? item_type : no_text();
}

bool Value::as_bool(bool fallback) const
{
    return code == 'b' ? integer != 0 : fallback;
}

long long Value::as_int(long long fallback) const
{
    if (is_signed(code)) {
        return static_cast<long long>(integer);
    }
    if (is_unsigned(code) &&
        integer <=
                static_cast<uint64_t>(std::numeric_limits<long long>::max())) {
        return static_cast<long long>(integer);
    }
    return fallback;
}

uint64_t Value::as_uint(uint64_t fallback) const
{
    if (is_unsigned(code) ||
        (is_signed(code) && static_cast<long long>(integer) >= 0)) {
        return integer;
    }
    return fallback;
}

double Value::as_real(double fallback) const
{
    return code == 'd' ? fraction : fallback;
}

const std::string& Value::as_string() const
{
    return code == 's' || code == 'o' || code == 'g' ? text : no_text();
}

const std::string& Value::as_bytes() const
{
    return code == 'a' && item_type == "y" ? text : no_text();
}

const Value& Value::unwrapped() const
{
    const Value* value = this;
    while (value->code == 'v' && !value->items().empty()) {
        value = &value->items().front();
    }
    return *value;
}

const Value& Value::at(size_t index) const
{
    return index < items().size() ? items()[index].unwrapped() : no_value();
}

const Value& Value::lookup(const std::string& key) const
{
    const Value& dict = unwrapped();
    if (dict.code != 'a') {
        return no_value();
    }
    for (const Value& item : dict.items()) {
        if (item.code == '{' && item.items().size() == 2 &&
            item.items().front().as_string() == key) {
            return item.at(1);
        }
    }
    return no_value();
}

} // namespace tiny::dbus
