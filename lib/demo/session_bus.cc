#include "demo/session_bus.h"

namespace tiny::demo {

tiny::dbus::Bus* SessionBus::get(std::string& why)
{
    if (!tried) {
        tried = true;
        bus = connect(failure);
    }
    if (!bus) {
        why = "no session bus: " + failure;
        return nullptr;
    }
    if (!bus->connected()) {
        why = "the connection to the session bus is lost";
        return nullptr;
    }
    return bus.get();
}

Result call_failed(const tiny::dbus::Message& reply, const std::string& service)
{
    if (reply.error_name == "org.freedesktop.DBus.Error.ServiceUnknown" ||
        reply.error_name == "org.freedesktop.DBus.Error.NameHasNoOwner") {
        return Result::unsupported("nobody offers " + service);
    }
    return Result::fail(service + ": " + reply.error_text(),
                        Json::object().set("error", reply.error_name));
}

} // namespace tiny::demo
