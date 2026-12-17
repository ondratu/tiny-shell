#ifdef TINY_HAVE_LUA

#include "plugin/dbus_binding.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <new>
#include <string>
#include <utility>
#include <vector>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
}

#include "dbus/bus.h"
#include "dbus/message.h"
#include "dbus/value.h"

namespace tiny::plugin {

namespace {

using dbus::Bus;
using dbus::BusType;
using dbus::Message;
using dbus::Value;
using namespace std::chrono_literals;

constexpr const char* bus_meta = "tiny.dbus.bus";
constexpr const char* handle_meta = "tiny.dbus.handle";
constexpr const char* variant_meta = "tiny.dbus.variant";
constexpr const char* request_meta = "tiny.dbus.request";

// the addresses are the keys of the registry and of a request
const char impl_key = 1;
const char request_key = 2;

//! The depth of the containers that the specification allows
constexpr int max_depth = 32;
constexpr size_t max_signature = 255;
//! What one plugin may hold at once; a plugin that needs more has a bug
constexpr size_t max_calls = 256;
constexpr size_t max_subscriptions = 64;
constexpr size_t max_exports = 16;
constexpr size_t max_incoming = 32;
//! The caller has given up by then (the usual timeout of a call is 25 s, the
//! one of a program that asks the user, as the agent of bluez, is longer)
constexpr auto incoming_life = 120s;
constexpr long long longest_timeout_ms = 10LL * 60 * 1000;
constexpr const char* property_interface = "org.freedesktop.DBus.Properties";

struct Link;

//! A call that came to an object of the plugin and is not answered yet
struct Incoming {
    Link* link = nullptr;
    Message call;
    tiny::Timers::Id timer = 0;
};

//! A call that waited when its bus was lost and the plugin asked for a new
//! one: its function is told the loss from the loop, as the others were
struct Lost {
    int ref = LUA_NOREF;
    bool property = false;
    tiny::Timers::Id timer = 0;
};

} // namespace

struct DbusBinding::Impl {
    lua_State* L = nullptr;
    Services services;
    std::shared_ptr<Link> links[2]; //!< the session bus, the system bus
    std::map<unsigned, Incoming> incoming;
    unsigned next_incoming = 1;
    std::map<unsigned, Lost> lost;
    unsigned next_lost = 1;
};

namespace {

using Impl = DbusBinding::Impl;

//! What a plugin holds of one bus
struct Link {
    Impl* impl = nullptr; //!< null when it is closed
    std::shared_ptr<Bus> bus;
    unsigned next = 1;
    struct Call {
        Bus::Id id = 0;
        int ref = LUA_NOREF;
        bool property = false;
        tiny::Timers::Id late = 0; //!< the error of a call that was not sent
    };
    std::map<unsigned, Call> calls;
    struct Subscription {
        Bus::Id id = 0;
        int ref = LUA_NOREF;
    };
    std::map<unsigned, Subscription> subscriptions;
    struct Export {
        unsigned key = 0;
        int ref = LUA_NOREF;
    };
    std::map<std::string, Export> exports;

    Link() = default;
    ~Link();
    Link(const Link&) = delete;
    Link& operator=(const Link&) = delete;

    //! End everything. `bus_lost`: the calls that wait are told so later (the
    //! plugin may be in the function of one of them), else they are dropped.
    void close(bool bus_lost = false);
};

void tell_lost(Impl& impl, int ref, bool property);

void Link::close(bool bus_lost)
{
    if (impl == nullptr) {
        return;
    }
    Impl& owner = *impl;
    impl = nullptr; // nothing below may start something
    for (const auto& [key, call] : calls) {
        bus->cancel(call.id);
        if (call.late != 0) {
            owner.services.timers->cancel(call.late);
        }
        if (bus_lost) {
            tell_lost(owner, call.ref, call.property);
        } else {
            luaL_unref(owner.L, LUA_REGISTRYINDEX, call.ref);
        }
    }
    calls.clear();
    for (const auto& [key, subscription] : subscriptions) {
        bus->unsubscribe(subscription.id);
        luaL_unref(owner.L, LUA_REGISTRYINDEX, subscription.ref);
    }
    subscriptions.clear();
    for (const auto& [path, object] : exports) {
        bus->remove_object(path);
        luaL_unref(owner.L, LUA_REGISTRYINDEX, object.ref);
    }
    exports.clear();
    for (auto it = owner.incoming.begin(); it != owner.incoming.end();) {
        if (it->second.link == this) {
            owner.services.timers->cancel(it->second.timer);
            it = owner.incoming.erase(it);
        } else {
            ++it;
        }
    }
}

Link::~Link()
{
    close();
}

Impl& impl_of(lua_State* L)
{
    lua_rawgetp(L, LUA_REGISTRYINDEX, &impl_key);
    auto* impl = static_cast<Impl*>(lua_touserdata(L, -1));
    lua_pop(L, 1);
    return *impl;
}

// ---- the errors ----

// Raising an error in Lua jumps over the C++ objects that are alive, so a
// function that makes objects pushes the message and returns -1, and the
// function that Lua calls (where nothing is alive) raises it. The same as in
// host.cc.

int fail(lua_State* L, const std::string& message)
{
    lua_pushlstring(L, message.data(), message.size());
    return -1;
}

int finish(lua_State* L, int result)
{
    return result < 0 ? lua_error(L) : result;
}

// ---- a value of D-Bus to Lua ----

void push_value(lua_State* L, const Value& value, int depth);

// a value holds values: the readers of them call themselves
// NOLINTNEXTLINE(misc-no-recursion)
void push_sequence(lua_State* L, const std::vector<Value>& items, int depth)
{
    lua_createtable(L, static_cast<int>(items.size()), 0);
    lua_Integer index = 1;
    for (const Value& item : items) {
        push_value(L, item, depth + 1);
        lua_rawseti(L, -2, index++);
    }
}

//! `a{..}` as a table: the key is the key, a key that Lua can't use is left
// NOLINTNEXTLINE(misc-no-recursion)
void push_dictionary(lua_State* L, const std::vector<Value>& entries, int depth)
{
    lua_createtable(L, 0, static_cast<int>(entries.size()));
    for (const Value& entry : entries) {
        if (entry.items().size() != 2) {
            continue;
        }
        push_value(L, entry.at(0), depth + 1);
        const bool useless = lua_type(L, -1) == LUA_TNIL ||
                             (lua_type(L, -1) == LUA_TNUMBER &&
                              std::isnan(lua_tonumber(L, -1)));
        if (useless) {
            lua_pop(L, 1);
            continue;
        }
        push_value(L, entry.at(1), depth + 1);
        lua_rawset(L, -3);
    }
}

// a value holds values: the readers of them call themselves
// NOLINTNEXTLINE(misc-no-recursion)
void push_value(lua_State* L, const Value& value, int depth)
{
    const Value& v = value.unwrapped();
    if (depth > max_depth || lua_checkstack(L, 8) == 0) {
        lua_pushnil(L);
        return;
    }
    switch (v.type()) {
        case 'b':
            lua_pushboolean(L, v.as_bool() ? 1 : 0);
            break;
        case 'y':
        case 'n':
        case 'q':
        case 'i':
        case 'u':
        case 'x':
            lua_pushinteger(L, v.as_int());
            break;
        case 't': {
            const uint64_t number = v.as_uint();
            if (number <= static_cast<uint64_t>(
                                  std::numeric_limits<lua_Integer>::max())) {
                lua_pushinteger(L, static_cast<lua_Integer>(number));
            } else {
                lua_pushnumber(L, static_cast<lua_Number>(number));
            }
            break;
        }
        case 'd':
            lua_pushnumber(L, v.as_real());
            break;
        case 's':
        case 'o':
        case 'g':
            lua_pushlstring(L, v.as_string().data(), v.as_string().size());
            break;
        case 'a':
            if (v.element() == "y") {
                lua_pushlstring(L, v.as_bytes().data(), v.as_bytes().size());
            } else if (!v.element().empty() && v.element().front() == '{') {
                push_dictionary(L, v.items(), depth);
            } else {
                push_sequence(L, v.items(), depth);
            }
            break;
        case '(':
            push_sequence(L, v.items(), depth);
            break;
        default: // a file descriptor, or nothing
            lua_pushnil(L);
            break;
    }
}

//! The arguments of a message as a table
void push_values(lua_State* L, const Message& message)
{
    push_sequence(L, message.args, 0);
}

void set_text(lua_State* L, const char* name, const std::string& value)
{
    lua_pushlstring(L, value.data(), value.size());
    lua_setfield(L, -2, name);
}

// ---- a value of Lua to D-Bus ----

//! The end of the complete type that starts at `pos`, `npos` when it is not
//! one
// NOLINTNEXTLINE(misc-no-recursion)
size_t type_end(const std::string& signature, size_t pos, int depth)
{
    if (pos >= signature.size() || depth > max_depth) {
        return std::string::npos;
    }
    const char code = signature[pos];
    if (std::string("ybnqiuxtdsogv").find(code) != std::string::npos) {
        return pos + 1;
    }
    if (code == 'a') {
        if (pos + 1 < signature.size() && signature[pos + 1] == '{') {
            // a key is of a basic type
            if (pos + 2 >= signature.size() ||
                std::string("ybnqiuxtdsog").find(signature[pos + 2]) ==
                        std::string::npos) {
                return std::string::npos;
            }
            const size_t end = type_end(signature, pos + 3, depth + 1);
            return end != std::string::npos && end < signature.size() &&
                                   signature[end] == '}'
                           ? end + 1
                           : std::string::npos;
        }
        return type_end(signature, pos + 1, depth + 1);
    }
    if (code == '(') {
        size_t at = pos + 1;
        if (at < signature.size() && signature[at] == ')') {
            return std::string::npos; // a structure has a member
        }
        while (at < signature.size() && signature[at] != ')') {
            at = type_end(signature, at, depth + 1);
            if (at == std::string::npos) {
                return at;
            }
        }
        return at < signature.size() ? at + 1 : std::string::npos;
    }
    return std::string::npos;
}

//! The number of the complete types of a signature, -1 when it is not valid
int count_types(const std::string& signature)
{
    if (signature.size() > max_signature) {
        return -1;
    }
    int count = 0;
    size_t pos = 0;
    while (pos < signature.size()) {
        pos = type_end(signature, pos, 0);
        if (pos == std::string::npos) {
            return -1;
        }
        ++count;
    }
    return count;
}

//! The text of a field of a table, as it is (no metatable, no conversion)
bool raw_text(lua_State* L, int table, const char* name, std::string& out,
              bool required, std::string& error)
{
    lua_pushstring(L, name);
    lua_rawget(L, table);
    const int type = lua_type(L, -1);
    bool good = true;
    if (type == LUA_TSTRING) {
        size_t length = 0;
        const char* text = lua_tolstring(L, -1, &length);
        out.assign(text, length);
    } else if (type != LUA_TNIL || required) {
        error = std::string(name) + " must be a text";
        good = false;
    }
    lua_pop(L, 1);
    return good;
}

/**
 * @short The values of a Lua table as a signature says.
 *
 * Nothing here raises an error of Lua (the objects of C++ are alive): a value
 * that does not fit gives false and `error`.
 */
class Encoder {
  public:
    explicit Encoder(lua_State* state): L(state) {}

    //! The items 1, 2, ... of the table at `table`, one for every type of
    //! `signature`
    bool arguments(int table, const std::string& signature,
                   std::vector<Value>& out)
    {
        const int count = count_types(signature);
        if (count < 0) {
            error = "the signature is not valid";
            return false;
        }
        table = lua_absindex(L, table);
        if (count == 0 && lua_isnoneornil(L, table)) {
            return true;
        }
        if (!lua_istable(L, table)) {
            error = "the arguments are a table";
            return false;
        }
        if (lua_rawlen(L, table) != static_cast<size_t>(count)) {
            error = "the signature has " + std::to_string(count) +
                    " values, the table " +
                    std::to_string(lua_rawlen(L, table));
            return false;
        }
        size_t pos = 0;
        for (int i = 1; i <= count; ++i) {
            lua_rawgeti(L, table, i);
            Value value;
            const bool good = encode(lua_gettop(L), signature, pos, 0, value);
            lua_pop(L, 1);
            if (!good) {
                error = "value " + std::to_string(i) + ": " + error;
                return false;
            }
            out.push_back(std::move(value));
        }
        return true;
    }

    std::string error;

  private:
    bool mismatch(const char* wanted)
    {
        error = std::string("expected ") + wanted;
        return false;
    }

    bool integer(int index, long long low, long long high, long long& out)
    {
        if (lua_type(L, index) != LUA_TNUMBER) {
            return mismatch("a number");
        }
        int isint = 0;
        const lua_Integer number = lua_tointegerx(L, index, &isint);
        if (isint == 0) {
            return mismatch("a whole number");
        }
        if (number < low || number > high) {
            error = "the number is out of the range";
            return false;
        }
        out = number;
        return true;
    }

    // a value holds values: the readers of them call themselves
    // NOLINTNEXTLINE(misc-no-recursion)
    bool encode(int index, const std::string& signature, size_t& pos, int depth,
                Value& out)
    {
        if (depth > max_depth || lua_checkstack(L, 8) == 0) {
            error = "the value is too deep";
            return false;
        }
        const size_t end = type_end(signature, pos, 0);
        if (end == std::string::npos) {
            error = "the signature is not valid";
            return false;
        }
        const char code = signature[pos];
        const std::string type = signature.substr(pos, end - pos);
        pos = end;
        long long number = 0;
        switch (code) {
            case 'y':
                if (!integer(index, 0, 255, number)) {
                    return false;
                }
                out = Value::byte(static_cast<uint8_t>(number));
                return true;
            case 'n':
                if (!integer(index, INT16_MIN, INT16_MAX, number)) {
                    return false;
                }
                out = Value::int16(static_cast<int16_t>(number));
                return true;
            case 'q':
                if (!integer(index, 0, UINT16_MAX, number)) {
                    return false;
                }
                out = Value::uint16(static_cast<uint16_t>(number));
                return true;
            case 'i':
                if (!integer(index, INT32_MIN, INT32_MAX, number)) {
                    return false;
                }
                out = Value::int32(static_cast<int32_t>(number));
                return true;
            case 'u':
                if (!integer(index, 0, UINT32_MAX, number)) {
                    return false;
                }
                out = Value::uint32(static_cast<uint32_t>(number));
                return true;
            case 'x':
                if (!integer(index, std::numeric_limits<long long>::min(),
                             std::numeric_limits<long long>::max(), number)) {
                    return false;
                }
                out = Value::int64(number);
                return true;
            case 't': // a number above the range of Lua is not made
                if (!integer(index, 0, std::numeric_limits<long long>::max(),
                             number)) {
                    return false;
                }
                out = Value::uint64(static_cast<uint64_t>(number));
                return true;
            case 'b':
                if (lua_type(L, index) != LUA_TBOOLEAN) {
                    return mismatch("true or false");
                }
                out = Value::boolean(lua_toboolean(L, index) != 0);
                return true;
            case 'd':
                if (lua_type(L, index) != LUA_TNUMBER) {
                    return mismatch("a number");
                }
                out = Value::real(lua_tonumber(L, index));
                return true;
            case 's':
            case 'o':
            case 'g':
                return text(index, code, out);
            case 'v':
                return variant(index, depth, out);
            case 'a':
                return array(index, type, depth, out);
            case '(':
                return structure(index, type, depth, out);
            default:
                error = "the signature is not valid";
                return false;
        }
    }

    bool text(int index, char code, Value& out)
    {
        if (lua_type(L, index) != LUA_TSTRING) {
            return mismatch("a text");
        }
        size_t length = 0;
        const char* data = lua_tolstring(L, index, &length);
        std::string text(data, length);
        if (code == 'o') {
            if (!dbus::valid_object_path(text)) {
                error = "not a valid path of an object";
                return false;
            }
            out = Value::object_path(std::move(text));
        } else if (code == 'g') {
            if (count_types(text) < 0) {
                error = "not a valid signature";
                return false;
            }
            out = Value::signature_of(std::move(text));
        } else {
            out = Value::string(std::move(text)); // the bus checks the text
        }
        return true;
    }

    // NOLINTNEXTLINE(misc-no-recursion)
    bool variant(int index, int depth, Value& out)
    {
        if (!lua_istable(L, index) || lua_getmetatable(L, index) == 0) {
            return mismatch("a variant (tiny.dbus.variant)");
        }
        luaL_getmetatable(L, variant_meta);
        const bool is_variant = lua_rawequal(L, -1, -2) != 0;
        lua_pop(L, 2);
        if (!is_variant) {
            return mismatch("a variant (tiny.dbus.variant)");
        }
        std::string signature;
        if (!raw_text(L, index, "signature", signature, true, error)) {
            return false;
        }
        if (count_types(signature) != 1) {
            error = "a variant has one type";
            return false;
        }
        lua_pushstring(L, "value");
        lua_rawget(L, index);
        size_t pos = 0;
        Value inner;
        const bool good =
                encode(lua_gettop(L), signature, pos, depth + 1, inner);
        lua_pop(L, 1);
        if (good) {
            out = Value::variant(std::move(inner));
        }
        return good;
    }

    // NOLINTNEXTLINE(misc-no-recursion)
    bool array(int index, const std::string& type, int depth, Value& out)
    {
        const std::string element = type.substr(1);
        if (element == "y" && lua_type(L, index) == LUA_TSTRING) {
            size_t length = 0;
            const char* data = lua_tolstring(L, index, &length);
            out = Value::bytes(std::string(data, length));
            return true;
        }
        if (!lua_istable(L, index)) {
            return mismatch("a table");
        }
        std::vector<Value> items;
        if (element.front() == '{') {
            const std::string key_type = element.substr(1, 1);
            const std::string value_type =
                    element.substr(2, element.size() - 3);
            lua_pushnil(L);
            while (lua_next(L, index) != 0) {
                const int value_index = lua_gettop(L);
                size_t key_pos = 0;
                size_t value_pos = 0;
                Value key;
                Value value;
                if (!encode(value_index - 1, key_type, key_pos, depth + 1,
                            key) ||
                    !encode(value_index, value_type, value_pos, depth + 1,
                            value)) {
                    return false;
                }
                items.push_back(Value::entry(std::move(key), std::move(value)));
                lua_pop(L, 1); // the value; the key stays for `lua_next`
            }
        } else {
            const size_t count = lua_rawlen(L, index);
            for (size_t i = 1; i <= count; ++i) {
                lua_rawgeti(L, index, static_cast<lua_Integer>(i));
                size_t item_pos = 0;
                Value item;
                const bool good = encode(lua_gettop(L), element, item_pos,
                                         depth + 1, item);
                lua_pop(L, 1);
                if (!good) {
                    error = "item " + std::to_string(i) + ": " + error;
                    return false;
                }
                items.push_back(std::move(item));
            }
        }
        out = Value::array(element, std::move(items));
        return true;
    }

    // NOLINTNEXTLINE(misc-no-recursion)
    bool structure(int index, const std::string& type, int depth, Value& out)
    {
        if (!lua_istable(L, index)) {
            return mismatch("a table");
        }
        const std::string members = type.substr(1, type.size() - 2);
        const int count = count_types(members);
        if (lua_rawlen(L, index) != static_cast<size_t>(count)) {
            error = "a structure of " + std::to_string(count) + " values";
            return false;
        }
        std::vector<Value> values;
        size_t pos = 0;
        for (int i = 1; i <= count; ++i) {
            lua_rawgeti(L, index, i);
            Value member;
            const bool good =
                    encode(lua_gettop(L), members, pos, depth + 1, member);
            lua_pop(L, 1);
            if (!good) {
                return false;
            }
            values.push_back(std::move(member));
        }
        out = Value::structure(std::move(values));
        return true;
    }

    lua_State* L;
};

// ---- the results that the functions of a plugin get ----

//! The result of a call: `ok`, and the `values` (or the `value` of a property)
//! or the `error` with its `message`
void push_result(lua_State* L, const Message& reply, bool property)
{
    lua_createtable(L, 0, 4);
    const bool good = reply.type == Message::Type::Return;
    lua_pushboolean(L, good ? 1 : 0);
    lua_setfield(L, -2, "ok");
    if (!good) {
        set_text(L, "error", reply.error_name);
        set_text(L, "message", reply.error_text());
        return;
    }
    if (property) {
        push_value(L, reply.arg(0), 0);
        lua_setfield(L, -2, "value");
    } else {
        push_values(L, reply);
        lua_setfield(L, -2, "values");
    }
}

//! A message that came: a signal or a call
void push_message(lua_State* L, const Message& message)
{
    lua_createtable(L, 0, 5);
    set_text(L, "sender", message.sender);
    set_text(L, "path", message.path);
    set_text(L, "interface", message.interface);
    set_text(L, "member", message.member);
    push_values(L, message);
    lua_setfield(L, -2, "values");
}

//! A call that was not sent, as the bus tells it
Message not_sent(const Link& link)
{
    Message rv;
    rv.type = Message::Type::Error;
    rv.error_name = link.bus->connected() ? dbus::error::failed
                                          : dbus::error::disconnected;
    rv.args.push_back(Value::string("the message can't be sent"));
    return rv;
}

//! The call waited when the connection was lost
void tell_lost(Impl& impl, int ref, bool property)
{
    const unsigned key = impl.next_lost++;
    Impl* const owner = &impl;
    Lost item;
    item.ref = ref;
    item.property = property;
    item.timer = impl.services.timers->after(0ms, [owner, key] {
        const auto it = owner->lost.find(key);
        if (it == owner->lost.end()) {
            return;
        }
        const Lost told = it->second;
        owner->lost.erase(it);
        Message reply;
        reply.type = Message::Type::Error;
        reply.error_name = dbus::error::disconnected;
        reply.args.push_back(Value::string("the connection is lost"));
        push_result(owner->L, reply, told.property);
        owner->services.call(told.ref, 1);
        luaL_unref(owner->L, LUA_REGISTRYINDEX, told.ref);
    });
    impl.lost[key] = item;
}

// ---- the objects of Lua ----

//! The userdata of a bus, a handle: they keep the link alive
struct BusRef {
    std::shared_ptr<Link> link;
};

struct HandleRef {
    std::shared_ptr<Link> link;
    bool exported = false;
    unsigned key = 0;
    std::string path;
};

template <class T>
T* make_object(lua_State* L, const char* meta)
{
    T* object = new (lua_newuserdata(L, sizeof(T))) T();
    luaL_setmetatable(L, meta);
    return object;
}

template <class T>
int object_gc(lua_State* L)
{
    static_cast<T*>(lua_touserdata(L, 1))->~T();
    return 0;
}

//! Take the function at `index` into the registry
int keep_function(lua_State* L, int index)
{
    lua_pushvalue(L, index);
    return luaL_ref(L, LUA_REGISTRYINDEX);
}

std::chrono::milliseconds timeout_of(lua_Number asked)
{
    if (!(asked >= 1)) { // also NaN
        return 1ms;
    }
    if (asked > static_cast<lua_Number>(longest_timeout_ms)) {
        return std::chrono::milliseconds(longest_timeout_ms);
    }
    return std::chrono::milliseconds(static_cast<long long>(asked));
}

//! Deliver the answer of a call to its function
void finish_call(Link& link, unsigned key, const Message& reply)
{
    const auto it = link.calls.find(key);
    if (it == link.calls.end() || link.impl == nullptr) {
        return;
    }
    const Impl& impl = *link.impl;
    const int ref = it->second.ref;
    const bool property = it->second.property;
    link.calls.erase(it);
    push_result(impl.L, reply, property);
    impl.services.call(ref, 1);
    luaL_unref(impl.L, LUA_REGISTRYINDEX, ref);
}

//! Send `message`; `function` (at `index` of the stack) gets the answer
int start_call(lua_State* L, Link& link, Message message, int index,
               std::chrono::milliseconds timeout, bool property)
{
    if (link.impl == nullptr) {
        return fail(L, "the bus is closed");
    }
    if (link.calls.size() >= max_calls) {
        return fail(L, "too many calls wait for an answer");
    }
    const unsigned key = link.next++;
    Link::Call call;
    call.ref = keep_function(L, index);
    call.property = property;
    Link* const self = &link;
    call.id = link.bus->call(
            std::move(message),
            [self, key](const Message& reply) {
                finish_call(*self, key, reply);
            },
            timeout);
    if (call.id == 0) {
        // told later, as when the bus had answered: the function is never
        // called while the plugin is still in the call that asked for it
        call.late = link.impl->services.timers->after(0ms, [self, key] {
            const auto it = self->calls.find(key);
            if (it != self->calls.end()) {
                it->second.late = 0;
            }
            finish_call(*self, key, not_sent(*self));
        });
    }
    link.calls[key] = call;
    return 0;
}

//! The names of a call are checked: what the bus gets is valid
bool check_names(const std::string& destination, const std::string& path,
                 const std::string& interface, const std::string& member,
                 std::string& error)
{
    if (!dbus::valid_bus_name(destination)) {
        error = "dest is not a valid name on the bus";
    } else if (!dbus::valid_object_path(path)) {
        error = "path is not a valid path of an object";
    } else if (!dbus::valid_interface(interface)) {
        error = "interface is not a valid name of an interface";
    } else if (!dbus::valid_member(member)) {
        error = "member is not a valid name of a method";
    } else {
        return true;
    }
    return false;
}

BusRef& check_bus(lua_State* L, int index)
{
    return *static_cast<BusRef*>(luaL_checkudata(L, index, bus_meta));
}

// ---- bus:call{...}, fn ----

int call_impl(lua_State* L)
{
    const std::shared_ptr<Link> link = check_bus(L, 1).link;
    if (!lua_istable(L, 2)) {
        return fail(L, "the first argument is a table");
    }
    if (!lua_isfunction(L, 3)) {
        return fail(L, "the second argument is a function");
    }
    std::string destination;
    std::string path;
    std::string interface;
    std::string member;
    std::string signature;
    std::string error;
    if (!raw_text(L, 2, "dest", destination, true, error) ||
        !raw_text(L, 2, "path", path, true, error) ||
        !raw_text(L, 2, "interface", interface, true, error) ||
        !raw_text(L, 2, "member", member, true, error) ||
        !raw_text(L, 2, "signature", signature, false, error) ||
        !check_names(destination, path, interface, member, error)) {
        return fail(L, error);
    }
    std::vector<Value> args;
    Encoder encoder(L);
    lua_pushstring(L, "args");
    lua_rawget(L, 2);
    const bool encoded = encoder.arguments(lua_gettop(L), signature, args);
    lua_pop(L, 1);
    if (!encoded) {
        return fail(L, "args: " + encoder.error);
    }
    std::chrono::milliseconds timeout = Bus::default_timeout;
    lua_pushstring(L, "timeout");
    lua_rawget(L, 2);
    if (lua_type(L, -1) == LUA_TNUMBER) {
        timeout = timeout_of(lua_tonumber(L, -1));
    }
    lua_pop(L, 1);
    return start_call(L, *link,
                      Message::call(destination, path, interface, member,
                                    std::move(args)),
                      3, timeout, false);
}

int l_bus_call(lua_State* L)
{
    return finish(L, call_impl(L));
}

// ---- bus:get_property(dest, path, interface, name, fn) ----

int get_property_impl(lua_State* L)
{
    const std::shared_ptr<Link> link = check_bus(L, 1).link;
    std::string text[4];
    for (int i = 0; i < 4; ++i) {
        if (lua_type(L, i + 2) != LUA_TSTRING) {
            return fail(L, "the destination, the path, the interface and the "
                           "name of the property are texts");
        }
        size_t length = 0;
        const char* data = lua_tolstring(L, i + 2, &length);
        text[i].assign(data, length);
    }
    if (!lua_isfunction(L, 6)) {
        return fail(L, "the last argument is a function");
    }
    std::string error;
    if (!check_names(text[0], text[1], text[2], "Get", error)) {
        return fail(L, error);
    }
    if (text[3].empty()) {
        return fail(L, "the name of the property is empty");
    }
    return start_call(
            L, *link,
            Message::call(text[0], text[1], property_interface, "Get",
                          {Value::string(text[2]), Value::string(text[3])}),
            6, Bus::default_timeout, true);
}

int l_bus_get_property(lua_State* L)
{
    return finish(L, get_property_impl(L));
}

// ---- bus:subscribe{...}, fn ----

int subscribe_impl(lua_State* L)
{
    const std::shared_ptr<Link> link = check_bus(L, 1).link;
    if (!lua_istable(L, 2)) {
        return fail(L, "the first argument is a table");
    }
    if (!lua_isfunction(L, 3)) {
        return fail(L, "the second argument is a function");
    }
    if (link->impl == nullptr) {
        return fail(L, "the bus is closed");
    }
    if (!link->bus->connected()) {
        return fail(L, "the connection to the bus is lost");
    }
    dbus::Match match;
    std::string error;
    if (!raw_text(L, 2, "sender", match.sender, false, error) ||
        !raw_text(L, 2, "path", match.path, false, error) ||
        !raw_text(L, 2, "interface", match.interface, false, error) ||
        !raw_text(L, 2, "member", match.member, false, error) ||
        !raw_text(L, 2, "arg0", match.arg0, false, error)) {
        return fail(L, error);
    }
    if (match.sender.empty() && match.path.empty() && match.interface.empty()) {
        return fail(L, "a signal is asked for by its sender, path or "
                       "interface");
    }
    if ((!match.sender.empty() && !dbus::valid_bus_name(match.sender)) ||
        (!match.path.empty() && !dbus::valid_object_path(match.path)) ||
        (!match.interface.empty() && !dbus::valid_interface(match.interface)) ||
        (!match.member.empty() && !dbus::valid_member(match.member))) {
        return fail(L, "a name of the signal is not valid");
    }
    if (link->subscriptions.size() >= max_subscriptions) {
        return fail(L, "too many signals are followed");
    }
    const unsigned key = link->next++;
    Link* const self = link.get();
    Link::Subscription subscription;
    subscription.ref = keep_function(L, 3);
    subscription.id =
            link->bus->subscribe(match, [self, key](const Message& m) {
                const auto it = self->subscriptions.find(key);
                if (it == self->subscriptions.end() || self->impl == nullptr) {
                    return;
                }
                const Impl& impl = *self->impl;
                push_message(impl.L, m);
                impl.services.call(it->second.ref, 1);
            });
    link->subscriptions[key] = subscription;

    auto* handle = make_object<HandleRef>(L, handle_meta);
    handle->link = link;
    handle->key = key;
    return 1;
}

int l_bus_subscribe(lua_State* L)
{
    return finish(L, subscribe_impl(L));
}

// ---- bus:export(path, fn) ----

//! A call came to the object at `path`: the function of the plugin gets it
//! and answers with `request:reply()` now or later
Message serve_call(Link& link, const std::string& path, const Message& call)
{
    const auto object = link.exports.find(path);
    if (object == link.exports.end() || link.impl == nullptr) {
        return Message::error_to(call, dbus::error::unknown_object,
                                 "No such object: " + path);
    }
    Impl& impl = *link.impl;
    unsigned id = 0;
    if (!call.no_reply) {
        if (impl.incoming.size() >= max_incoming) {
            return Message::error_to(call, dbus::error::limits,
                                     "too many calls wait for an answer");
        }
        id = impl.next_incoming++;
        Incoming waiting;
        waiting.link = &link;
        waiting.call = call;
        Impl* const owner = &impl;
        waiting.timer = impl.services.timers->after(incoming_life, [owner, id] {
            owner->incoming.erase(id); // nobody waits for it any more
        });
        impl.incoming[id] = std::move(waiting);
    }
    lua_State* L = impl.L;
    push_message(L, call);
    lua_pushinteger(L, static_cast<lua_Integer>(id));
    lua_rawsetp(L, -2, &request_key);
    luaL_setmetatable(L, request_meta);
    const bool good = impl.services.call(object->second.ref, 1);
    const auto left = impl.incoming.find(id);
    if (id == 0 || left == impl.incoming.end()) {
        return {}; // answered, or no answer is wanted
    }
    if (!good) { // the plugin failed: the caller is told, not left waiting
        impl.services.timers->cancel(left->second.timer);
        impl.incoming.erase(left);
        return Message::error_to(call, dbus::error::failed,
                                 "the plugin failed");
    }
    return {}; // the plugin answers later
}

int export_impl(lua_State* L)
{
    const std::shared_ptr<Link> link = check_bus(L, 1).link;
    if (lua_type(L, 2) != LUA_TSTRING) {
        return fail(L, "the first argument is the path of the object");
    }
    if (!lua_isfunction(L, 3)) {
        return fail(L, "the second argument is a function");
    }
    if (link->impl == nullptr) {
        return fail(L, "the bus is closed");
    }
    if (!link->bus->connected()) {
        return fail(L, "the connection to the bus is lost");
    }
    size_t length = 0;
    const char* data = lua_tolstring(L, 2, &length);
    const std::string path(data, length);
    if (!dbus::valid_object_path(path)) {
        return fail(L, "not a valid path of an object");
    }
    const auto old = link->exports.find(path);
    if (old == link->exports.end() && link->exports.size() >= max_exports) {
        return fail(L, "too many objects");
    }
    // the plugins share the connection: one does not take over the object of
    // another (nor remove it when it ends)
    if (old == link->exports.end() && link->bus->has_object(path)) {
        return fail(L, "another plugin has an object at this path");
    }
    if (old != link->exports.end()) { // the new function takes the place
        luaL_unref(L, LUA_REGISTRYINDEX, old->second.ref);
    }
    Link::Export object;
    object.key = link->next++;
    object.ref = keep_function(L, 3);
    link->exports[path] = object;
    Link* const self = link.get();
    link->bus->export_object(path, [self, path](const Message& call) {
        return serve_call(*self, path, call);
    });

    auto* handle = make_object<HandleRef>(L, handle_meta);
    handle->link = link;
    handle->exported = true;
    handle->key = object.key;
    handle->path = path;
    return 1;
}

int l_bus_export(lua_State* L)
{
    return finish(L, export_impl(L));
}

// ---- handle:cancel() ----

int l_handle_cancel(lua_State* L)
{
    auto& handle = *static_cast<HandleRef*>(luaL_checkudata(L, 1, handle_meta));
    Link& link = *handle.link;
    if (link.impl == nullptr) {
        return 0; // closed: everything is gone
    }
    if (handle.exported) {
        const auto it = link.exports.find(handle.path);
        if (it != link.exports.end() && it->second.key == handle.key) {
            link.bus->remove_object(handle.path);
            luaL_unref(L, LUA_REGISTRYINDEX, it->second.ref);
            link.exports.erase(it);
        }
    } else {
        const auto it = link.subscriptions.find(handle.key);
        if (it != link.subscriptions.end()) {
            link.bus->unsubscribe(it->second.id);
            luaL_unref(L, LUA_REGISTRYINDEX, it->second.ref);
            link.subscriptions.erase(it);
        }
    }
    return 0;
}

// ---- request:reply(signature, values), request:fail(name, text) ----

//! The call that the request stands for; null when it is answered already or
//! too late
const Incoming* waiting_call(lua_State* L)
{
    if (!lua_istable(L, 1)) {
        return nullptr;
    }
    lua_rawgetp(L, 1, &request_key);
    const lua_Integer id = lua_tointeger(L, -1);
    lua_pop(L, 1);
    Impl& impl = impl_of(L);
    const auto it = impl.incoming.find(static_cast<unsigned>(id));
    return it == impl.incoming.end() ? nullptr : &it->second;
}

//! Send the answer and forget the call
int answer(lua_State* L, const Incoming& waiting, const Message& message)
{
    Impl& impl = impl_of(L);
    const bool sent = waiting.link->bus->send(message);
    impl.services.timers->cancel(waiting.timer);
    for (auto it = impl.incoming.begin(); it != impl.incoming.end(); ++it) {
        if (&it->second == &waiting) {
            impl.incoming.erase(it);
            break;
        }
    }
    lua_pushboolean(L, sent ? 1 : 0);
    if (sent) {
        return 1;
    }
    lua_pushstring(L, "the answer can't be sent");
    return 2;
}

int reply_impl(lua_State* L)
{
    if (!lua_istable(L, 1)) {
        return fail(L, "use request:reply()");
    }
    std::string signature;
    if (lua_type(L, 2) == LUA_TSTRING) {
        size_t length = 0;
        const char* data = lua_tolstring(L, 2, &length);
        signature.assign(data, length);
    } else if (!lua_isnoneornil(L, 2)) {
        return fail(L, "the signature is a text");
    }
    const Incoming* const waiting = waiting_call(L);
    if (waiting == nullptr) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "the call is answered already, or it is too late");
        return 2;
    }
    std::vector<Value> values;
    Encoder encoder(L);
    if (!encoder.arguments(3, signature, values)) {
        return fail(L, "values: " + encoder.error);
    }
    return answer(L, *waiting, Message::reply_to(waiting->call, values));
}

int l_request_reply(lua_State* L)
{
    return finish(L, reply_impl(L));
}

int fail_request_impl(lua_State* L)
{
    if (!lua_istable(L, 1)) {
        return fail(L, "use request:fail()");
    }
    if (lua_type(L, 2) != LUA_TSTRING) {
        return fail(L, "the name of the error is a text");
    }
    size_t length = 0;
    const char* data = lua_tolstring(L, 2, &length);
    const std::string name(data, length);
    if (!dbus::valid_interface(name)) {
        return fail(L, "not a valid name of an error");
    }
    std::string text;
    if (lua_type(L, 3) == LUA_TSTRING) {
        data = lua_tolstring(L, 3, &length);
        text.assign(data, length);
    } else if (!lua_isnoneornil(L, 3)) {
        return fail(L, "the text of the error is a text");
    }
    const Incoming* const waiting = waiting_call(L);
    if (waiting == nullptr) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "the call is answered already, or it is too late");
        return 2;
    }
    return answer(L, *waiting, Message::error_to(waiting->call, name, text));
}

int l_request_fail(lua_State* L)
{
    return finish(L, fail_request_impl(L));
}

// ---- tiny.dbus.system(), session(), variant() ----

int open_bus(lua_State* L, BusType type)
{
    Impl& impl = impl_of(L);
    std::shared_ptr<Link>& slot = impl.links[type == BusType::System ? 1 : 0];
    if (slot && slot->impl != nullptr && !slot->bus->connected()) {
        // the connection is lost: what it held is gone, the calls that wait
        // are told so from the loop
        slot->close(true);
    }
    if (!slot || slot->impl == nullptr) {
        if (slot && impl.services.retire) { // we may be in a call of its bus
            impl.services.retire(slot->bus);
        }
        std::string error = "no bus";
        std::shared_ptr<Bus> bus;
        if (impl.services.bus) {
            bus = impl.services.bus(type, error);
        }
        if (!bus) {
            lua_pushnil(L);
            lua_pushlstring(L, error.data(), error.size());
            return 2;
        }
        slot = std::make_shared<Link>();
        slot->impl = &impl;
        slot->bus = std::move(bus);
    }
    make_object<BusRef>(L, bus_meta)->link = slot;
    return 1;
}

int l_system(lua_State* L)
{
    return open_bus(L, BusType::System);
}

int l_session(lua_State* L)
{
    return open_bus(L, BusType::Session);
}

int l_variant(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TSTRING);
    luaL_checkany(L, 2);
    lua_createtable(L, 0, 2);
    lua_pushvalue(L, 1);
    lua_setfield(L, -2, "signature");
    lua_pushvalue(L, 2);
    lua_setfield(L, -2, "value");
    luaL_setmetatable(L, variant_meta);
    return 1;
}

void make_class(lua_State* L, const char* name, const luaL_Reg* methods,
                lua_CFunction collector)
{
    luaL_newmetatable(L, name);
    lua_newtable(L);
    luaL_setfuncs(L, methods, 0);
    lua_setfield(L, -2, "__index");
    if (collector != nullptr) {
        lua_pushcfunction(L, collector);
        lua_setfield(L, -2, "__gc");
    }
    lua_pop(L, 1);
}

const luaL_Reg bus_methods[] = {{"call", l_bus_call},
                                {"get_property", l_bus_get_property},
                                {"subscribe", l_bus_subscribe},
                                {"export", l_bus_export},
                                {nullptr, nullptr}};

const luaL_Reg handle_methods[] = {{"cancel", l_handle_cancel},
                                   {nullptr, nullptr}};

const luaL_Reg request_methods[] = {{"reply", l_request_reply},
                                    {"fail", l_request_fail},
                                    {nullptr, nullptr}};

const luaL_Reg dbus_functions[] = {{"system", l_system},
                                   {"session", l_session},
                                   {"variant", l_variant},
                                   {nullptr, nullptr}};

} // namespace

DbusBinding::DbusBinding(lua_State* L, Services services):
    impl(std::make_unique<Impl>())
{
    impl->L = L;
    impl->services = std::move(services);
    lua_pushlightuserdata(L, impl.get());
    lua_rawsetp(L, LUA_REGISTRYINDEX, &impl_key);
    make_class(L, bus_meta, bus_methods, object_gc<BusRef>);
    make_class(L, handle_meta, handle_methods, object_gc<HandleRef>);
    make_class(L, request_meta, request_methods, nullptr);
    luaL_newmetatable(L, variant_meta);
    lua_pop(L, 1);

    lua_getglobal(L, "tiny");
    luaL_newlib(L, dbus_functions);
    lua_setfield(L, -2, "dbus");
    lua_pop(L, 1);
}

DbusBinding::~DbusBinding()
{
    for (const auto& link : impl->links) {
        if (link) {
            link->close();
        }
    }
    for (const auto& [id, waiting] : impl->incoming) {
        impl->services.timers->cancel(waiting.timer);
    }
    for (const auto& [key, item] : impl->lost) {
        impl->services.timers->cancel(item.timer);
        luaL_unref(impl->L, LUA_REGISTRYINDEX, item.ref);
    }
}

} // namespace tiny::plugin

#endif // TINY_HAVE_LUA
