#include "wm/portal_settings.h"

#include <utility>
#include <vector>

#include "object.h"

namespace tiny::wm {

namespace {

using tiny::dbus::Message;
using tiny::dbus::Value;

constexpr const char* service_name = "org.freedesktop.impl.portal.desktop."
                                     "tiny-shell";
constexpr const char* service_path = "/org/freedesktop/portal/desktop";
constexpr const char* service_interface =
        "org.freedesktop.impl.portal.Settings";
//! The portal itself, which the programs ask when it runs (it does not run
//! on a system without `xdg-desktop-portal`; the shell is then its
//! `Settings`)
constexpr const char* portal_name = "org.freedesktop.portal.Desktop";
constexpr const char* portal_interface = "org.freedesktop.portal.Settings";
constexpr const char* properties = "org.freedesktop.DBus.Properties";
//! The version of the interface that is implemented
constexpr unsigned interface_version = 2;
constexpr const char* not_found = "org.freedesktop.portal.Error.NotFound";

std::string interface_xml(const char* name)
{
    return std::string(" <interface name=\"") + name +
           "\">\n"
           "  <property name=\"version\" type=\"u\" access=\"read\"/>\n"
           "  <method name=\"ReadAll\">\n"
           "   <arg name=\"namespaces\" type=\"as\" direction=\"in\"/>\n"
           "   <arg name=\"value\" type=\"a{sa{sv}}\" direction=\"out\"/>\n"
           "  </method>\n"
           "  <method name=\"ReadOne\">\n"
           "   <arg name=\"namespace\" type=\"s\" direction=\"in\"/>\n"
           "   <arg name=\"key\" type=\"s\" direction=\"in\"/>\n"
           "   <arg name=\"value\" type=\"v\" direction=\"out\"/>\n"
           "  </method>\n"
           "  <method name=\"Read\">\n"
           "   <arg name=\"namespace\" type=\"s\" direction=\"in\"/>\n"
           "   <arg name=\"key\" type=\"s\" direction=\"in\"/>\n"
           "   <arg name=\"value\" type=\"v\" direction=\"out\"/>\n"
           "  </method>\n"
           "  <signal name=\"SettingChanged\">\n"
           "   <arg name=\"namespace\" type=\"s\"/>\n"
           "   <arg name=\"key\" type=\"s\"/>\n"
           "   <arg name=\"value\" type=\"v\"/>\n"
           "  </signal>\n"
           " </interface>\n";
}

std::string introspection()
{
    return "<!DOCTYPE node PUBLIC \"-//freedesktop//DTD D-BUS Object "
           "Introspection 1.0//EN\" "
           "\"http://www.freedesktop.org/standards/dbus/1.0/"
           "introspect.dtd\">\n<node>\n" +
           interface_xml(service_interface) + interface_xml(portal_interface) +
           "</node>\n";
}

//! Whether a namespace of the call is asked for: the pattern is a name, or a
//! name that ends with `.*` (a prefix), or `*`
bool wanted(const std::string& pattern, const std::string& name)
{
    if (pattern.empty()) {
        return false;
    }
    if (pattern.back() != '*') {
        return pattern == name;
    }
    const std::string prefix = pattern.substr(0, pattern.size() - 1);
    // `org.freedesktop*` is `org.freedesktop.` and what is under it
    return prefix.empty() || name.compare(0, prefix.size(), prefix) == 0;
}

} // namespace

PortalSettings::PortalSettings(std::shared_ptr<tiny::dbus::Bus> bus_arg,
                               Variant variant):
    bus(std::move(bus_arg)), scope(*bus), current(variant)
{
    bus->export_object(service_path,
                       [this](const Message& call) { return on_call(call); });
    scope.call(tiny::dbus::request_name_call(service_name),
               [](const Message& reply) {
                   // a bus that is gone is told by its owner
                   if (tiny::dbus::name_granted(reply) ||
                       reply.error_name == tiny::dbus::error::disconnected) {
                       return;
                   }
                   tiny::error("Can't be %s (another program is it?), "
                               "applications are not told the dark or light "
                               "look",
                               service_name);
               });
    // The programs ask the portal itself. Without `xdg-desktop-portal` nobody
    // answers, and libadwaita takes no look from anywhere else. A portal that
    // can be started (the file of its service) is left to start, it has more
    // to do than this.
    scope.call(
            Message::call("org.freedesktop.DBus", "/org/freedesktop/DBus",
                          "org.freedesktop.DBus", "ListActivatableNames", {}),
            [this](const Message& reply) {
                if (reply.type != Message::Type::Return ||
                    reply.arg(0).type() != 'a') {
                    return;
                }
                for (const Value& name : reply.arg(0).items()) {
                    if (name.type() == 's' && name.as_string() == portal_name) {
                        return;
                    }
                }
                take_portal();
            });
}

void PortalSettings::take_portal()
{
    scope.call(tiny::dbus::request_name_call(portal_name),
               [this](const Message& reply) {
                   // a running portal has the name already
                   portal = tiny::dbus::name_granted(reply);
               });
}

PortalSettings::~PortalSettings()
{
    scope.clear();
    bus->remove_object(service_path);
    bus->release_name(service_name);
    if (portal) {
        bus->release_name(portal_name);
    }
}

void PortalSettings::set_variant(Variant variant)
{
    if (variant == current) {
        return;
    }
    current = variant;
    const std::vector<Value> args = {
            Value::string(appearance), Value::string(color_scheme),
            Value::variant(Value::uint32(color_scheme_of(current)))};
    bus->send(Message::signal(service_path, service_interface, "SettingChanged",
                              args));
    if (portal) {
        bus->send(Message::signal(service_path, portal_interface,
                                  "SettingChanged", args));
    }
}

Message PortalSettings::on_call(const Message& call) const
{
    if (call.interface == "org.freedesktop.DBus.Introspectable" &&
        call.member == "Introspect") {
        return Message::reply_to(call, {Value::string(introspection())});
    }
    if (call.interface == properties) {
        return property(call);
    }
    if (call.interface.empty() || call.interface == service_interface ||
        call.interface == portal_interface) {
        if (call.member == "Read" || call.member == "ReadOne") {
            return read(call);
        }
        if (call.member == "ReadAll") {
            return read_all(call);
        }
    }
    return Message::error_to(call, tiny::dbus::error::unknown_method,
                             "No such method: " + call.member);
}

Message PortalSettings::read(const Message& call) const
{
    if (call.arg(0).type() != 's' || call.arg(1).type() != 's') {
        return Message::error_to(call, tiny::dbus::error::invalid_args,
                                 "Read takes two strings");
    }
    if (call.arg(0).as_string() != appearance ||
        call.arg(1).as_string() != color_scheme) {
        return Message::error_to(call, not_found,
                                 "Requested setting not found");
    }
    const Value value = Value::variant(Value::uint32(color_scheme_of(current)));
    // the portal wraps what `Read` gives once more, it is the old way
    return Message::reply_to(
            call, {call.interface == portal_interface && call.member == "Read"
                           ? Value::variant(value)
                           : value});
}

Message PortalSettings::read_all(const Message& call) const
{
    if (call.arg(0).type() != 'a') {
        return Message::error_to(call, tiny::dbus::error::invalid_args,
                                 "ReadAll takes a list of namespaces");
    }
    for (const Value& pattern : call.arg(0).items()) {
        if (pattern.type() != 's') {
            return Message::error_to(call, tiny::dbus::error::invalid_args,
                                     "ReadAll takes a list of strings");
        }
    }
    // an empty list asks for everything
    bool all = call.arg(0).items().empty();
    for (const Value& pattern : call.arg(0).items()) {
        all = all || wanted(pattern.as_string(), appearance);
    }
    std::vector<Value> namespaces;
    if (all) {
        namespaces.push_back(Value::entry(
                Value::string(appearance),
                Value::dictionary({{color_scheme, Value::uint32(color_scheme_of(
                                                          current))}})));
    }
    return Message::reply_to(call,
                             {Value::array("{sa{sv}}", std::move(namespaces))});
}

Message PortalSettings::property(const Message& call) const
{
    if (call.arg(0).type() != 's') {
        return Message::error_to(call, tiny::dbus::error::invalid_args,
                                 "The name of an interface is expected");
    }
    const bool ours = call.arg(0).as_string() == service_interface ||
                      call.arg(0).as_string() == portal_interface;
    if (call.member == "Get") {
        if (ours && call.arg(1).as_string() == "version") {
            return Message::reply_to(
                    call, {Value::variant(Value::uint32(interface_version))});
        }
        return Message::error_to(call, tiny::dbus::error::invalid_args,
                                 "No such property");
    }
    if (call.member == "GetAll") {
        return Message::reply_to(
                call,
                {ours ? Value::dictionary(
                                {{"version", Value::uint32(interface_version)}})
                      : Value::dictionary({})});
    }
    return Message::error_to(call, tiny::dbus::error::unknown_method,
                             "No such method: " + call.member);
}

} // namespace tiny::wm
