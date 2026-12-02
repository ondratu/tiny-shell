#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "dbus/value.h"

namespace tiny::dbus {

//! A message of D-Bus
struct Message {
    enum class Type { Invalid, Call, Return, Error, Signal };

    Type type = Type::Invalid;
    std::string sender; //!< set by the bus
    std::string destination;
    std::string path;
    std::string interface;
    std::string member;
    std::string error_name;
    uint32_t serial = 0;       //!< set by the transport
    uint32_t reply_serial = 0; //!< of a reply: the serial of the call
    bool no_reply = false;     //!< the caller does not want an answer
    //! Do not start a service that does not run for this message
    bool no_auto_start = false;
    std::vector<Value> args;

    static Message call(std::string destination, std::string path,
                        std::string interface, std::string member,
                        std::vector<Value> args = {});
    static Message signal(std::string path, std::string interface,
                          std::string member, std::vector<Value> args = {});
    static Message reply_to(const Message& call, std::vector<Value> args = {});
    static Message error_to(const Message& call, std::string name,
                            const std::string& text);

    //! The argument, unwrapped from variants; invalid when there is none
    const Value& arg(size_t index) const;

    //! What an error says: its text, or its name without one
    std::string error_text() const;
};

//! The names of the errors that are used
namespace error {
constexpr const char* failed = "org.freedesktop.DBus.Error.Failed";
constexpr const char* disconnected = "org.freedesktop.DBus.Error.Disconnected";
constexpr const char* no_reply = "org.freedesktop.DBus.Error.NoReply";
constexpr const char* unknown_method =
        "org.freedesktop.DBus.Error.UnknownMethod";
constexpr const char* unknown_object =
        "org.freedesktop.DBus.Error.UnknownObject";
constexpr const char* invalid_args = "org.freedesktop.DBus.Error.InvalidArgs";
constexpr const char* limits = "org.freedesktop.DBus.Error.LimitsExceeded";
} // namespace error

//! The names of the D-Bus specification; the names that come from programs are
//! checked before they are sent on
bool valid_bus_name(std::string_view name);
bool valid_object_path(std::string_view path);
bool valid_interface(std::string_view name); //!< error names too
bool valid_member(std::string_view name);

//! The call of `RequestName` of the bus, for a name that is not waited for in
//! a queue
Message request_name_call(const std::string& name);

//! Whether the reply to `request_name_call()` gives us the name
bool name_granted(const Message& reply);

//! The signals that are wanted; an empty member of it matches everything
struct Match {
    std::string sender; //!< a unique or a well known name
    std::string path;
    std::string interface;
    std::string member;
    std::string arg0; //!< the first argument, a string
};

//! The rule for `org.freedesktop.DBus.AddMatch`
std::string match_rule(const Match& match);

//! Whether the signal is wanted, all but the sender (it needs the owners of
//! the names, see `Bus`)
bool matches(const Match& match, const Message& signal);

} // namespace tiny::dbus
