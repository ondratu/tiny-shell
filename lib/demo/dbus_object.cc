#include "demo/dbus_object.h"

namespace tiny::demo {

std::optional<tiny::dbus::Message>
answer_object(const tiny::dbus::Message& call, const std::string& interface,
              const std::string& introspection,
              const std::vector<std::pair<std::string, tiny::dbus::Value>>&
                      properties)
{
    using tiny::dbus::Message;
    using tiny::dbus::Value;
    if (call.interface == "org.freedesktop.DBus.Introspectable" &&
        call.member == "Introspect") {
        return Message::reply_to(call, {Value::string(introspection)});
    }
    if (call.interface != "org.freedesktop.DBus.Properties") {
        return std::nullopt;
    }
    const bool ours = call.arg(0).as_string() == interface;
    if (call.member == "GetAll") {
        return Message::reply_to(
                call, {Value::dictionary(ours ? properties
                                              : decltype(properties){})});
    }
    if (call.member == "Get" && ours) {
        for (const auto& one : properties) {
            if (one.first == call.arg(1).as_string()) {
                return Message::reply_to(call, {Value::variant(one.second)});
            }
        }
    }
    return Message::error_to(call, tiny::dbus::error::invalid_args,
                             "no such property, and none can be set");
}

} // namespace tiny::demo
