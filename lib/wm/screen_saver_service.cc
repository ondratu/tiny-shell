#include "wm/screen_saver_service.h"

#include <utility>

#include "object.h"

namespace tiny::wm {

namespace {

using tiny::dbus::Message;
using tiny::dbus::Value;

constexpr const char* service_name = "org.freedesktop.ScreenSaver";
constexpr const char* service_interface = "org.freedesktop.ScreenSaver";
//! The path of the specification, and the one of older programs (KDE)
constexpr const char* paths[] = {"/org/freedesktop/ScreenSaver",
                                 "/ScreenSaver"};

constexpr const char* introspection =
        "<!DOCTYPE node PUBLIC \"-//freedesktop//DTD D-BUS Object "
        "Introspection 1.0//EN\" "
        "\"http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd\">\n"
        "<node>\n"
        " <interface name=\"org.freedesktop.ScreenSaver\">\n"
        "  <method name=\"Inhibit\">\n"
        "   <arg name=\"application_name\" type=\"s\" direction=\"in\"/>\n"
        "   <arg name=\"reason_for_inhibit\" type=\"s\" direction=\"in\"/>\n"
        "   <arg name=\"cookie\" type=\"u\" direction=\"out\"/>\n"
        "  </method>\n"
        "  <method name=\"UnInhibit\">\n"
        "   <arg name=\"cookie\" type=\"u\" direction=\"in\"/>\n"
        "  </method>\n"
        " </interface>\n"
        "</node>\n";

} // namespace

ScreenSaverService::ScreenSaverService(
        std::shared_ptr<tiny::dbus::Bus> bus_arg):
    bus(std::move(bus_arg)), scope(*bus)
{
    for (const char* path : paths) {
        bus->export_object(
                path, [this](const Message& call) { return on_call(call); });
    }
    scope.call(tiny::dbus::request_name_call(service_name),
               [](const Message& reply) {
                   // a bus that is gone is told by its owner
                   if (tiny::dbus::name_granted(reply) ||
                       reply.error_name == tiny::dbus::error::disconnected) {
                       return;
                   }
                   tiny::error("Can't be %s (another program is it?), a video "
                               "can't ask to keep the display on",
                               service_name);
               });
}

ScreenSaverService::~ScreenSaverService()
{
    scope.clear();
    for (const auto& item : programs) {
        bus->unwatch_name(item.second.watch);
    }
    for (const char* path : paths) {
        bus->remove_object(path);
    }
    bus->release_name(service_name);
}

Message ScreenSaverService::on_call(const Message& call)
{
    if (call.interface == "org.freedesktop.DBus.Introspectable" &&
        call.member == "Introspect") {
        return Message::reply_to(call, {Value::string(introspection)});
    }
    if (call.interface.empty() || call.interface == service_interface) {
        if (call.member == "Inhibit") {
            return inhibit(call);
        }
        if (call.member == "UnInhibit") {
            return uninhibit(call);
        }
    }
    return Message::error_to(call, tiny::dbus::error::unknown_method,
                             "No such method: " + call.member);
}

Message ScreenSaverService::inhibit(const Message& call)
{
    // without a sender there is nobody to see leave the bus
    if (call.arg(0).type() != 's' || call.arg(1).type() != 's' ||
        call.sender.empty()) {
        return Message::error_to(call, tiny::dbus::error::invalid_args,
                                 "Inhibit takes two strings");
    }
    const auto known = programs.find(call.sender);
    if (cookies.size() >= max_inhibitions ||
        (known != programs.end() && known->second.count >= max_per_program)) {
        return Message::error_to(call, tiny::dbus::error::limits,
                                 "Too many inhibitions");
    }
    const bool first = cookies.empty();
    do {
        ++last_cookie;
    } while (last_cookie == 0 || cookies.count(last_cookie) != 0);
    const uint32_t cookie = last_cookie;
    cookies.emplace(cookie, call.sender);
    Program& program = programs[call.sender];
    if (++program.count == 1) {
        program.watch = bus->watch_name(
                call.sender,
                [this, sender = call.sender](const std::string& owner) {
                    if (owner.empty()) {
                        drop(sender);
                    }
                });
    }
    TINY_LOG("%s keeps the display on: %s", call.arg(0).as_string().c_str(),
             call.arg(1).as_string().c_str());
    if (first) {
        changed();
    }
    return Message::reply_to(call, {Value::uint32(cookie)});
}

Message ScreenSaverService::uninhibit(const Message& call)
{
    const auto it =
            call.arg(0).type() == 'u'
                    ? cookies.find(static_cast<uint32_t>(call.arg(0).as_uint()))
                    : cookies.end();
    if (it == cookies.end() || it->second != call.sender) {
        return Message::error_to(call, tiny::dbus::error::invalid_args,
                                 "Not a cookie of yours");
    }
    cookies.erase(it);
    const auto program = programs.find(call.sender);
    if (--program->second.count == 0) {
        bus->unwatch_name(program->second.watch);
        programs.erase(program);
    }
    if (cookies.empty()) {
        changed();
    }
    return Message::reply_to(call);
}

void ScreenSaverService::drop(const std::string& sender)
{
    const auto program = programs.find(sender);
    if (program == programs.end()) {
        return;
    }
    bus->unwatch_name(program->second.watch);
    programs.erase(program);
    for (auto it = cookies.begin(); it != cookies.end();) {
        it = it->second == sender ? cookies.erase(it) : std::next(it);
    }
    if (cookies.empty()) {
        changed();
    }
}

void ScreenSaverService::changed()
{
    if (on_changed) {
        on_changed();
    }
}

} // namespace tiny::wm
