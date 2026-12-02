#include "wm/status_notifier.h"

#include <algorithm>
#include <utility>

#include "object.h"

namespace tiny::wm {

namespace {

using tiny::dbus::Message;
using tiny::dbus::Value;

constexpr const char* watcher_name = "org.kde.StatusNotifierWatcher";
constexpr const char* watcher_path = "/StatusNotifierWatcher";
constexpr const char* watcher_interface = "org.kde.StatusNotifierWatcher";
constexpr const char* item_interface = "org.kde.StatusNotifierItem";
constexpr const char* properties = "org.freedesktop.DBus.Properties";

constexpr const char* introspection =
        "<!DOCTYPE node PUBLIC \"-//freedesktop//DTD D-BUS Object "
        "Introspection 1.0//EN\" "
        "\"http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd\">\n"
        "<node>\n"
        " <interface name=\"org.kde.StatusNotifierWatcher\">\n"
        "  <method name=\"RegisterStatusNotifierItem\">\n"
        "   <arg name=\"service\" type=\"s\" direction=\"in\"/>\n"
        "  </method>\n"
        "  <method name=\"RegisterStatusNotifierHost\">\n"
        "   <arg name=\"service\" type=\"s\" direction=\"in\"/>\n"
        "  </method>\n"
        "  <property name=\"RegisteredStatusNotifierItems\" type=\"as\" "
        "access=\"read\"/>\n"
        "  <property name=\"IsStatusNotifierHostRegistered\" type=\"b\" "
        "access=\"read\"/>\n"
        "  <property name=\"ProtocolVersion\" type=\"i\" access=\"read\"/>\n"
        "  <signal name=\"StatusNotifierItemRegistered\">\n"
        "   <arg type=\"s\"/>\n"
        "  </signal>\n"
        "  <signal name=\"StatusNotifierItemUnregistered\">\n"
        "   <arg type=\"s\"/>\n"
        "  </signal>\n"
        "  <signal name=\"StatusNotifierHostRegistered\"/>\n"
        " </interface>\n"
        "</node>\n";

constexpr const char* property_names[] = {"RegisteredStatusNotifierItems",
                                          "IsStatusNotifierHostRegistered",
                                          "ProtocolVersion"};

} // namespace

StatusNotifier::StatusNotifier(tiny::dbus::Bus& bus_arg, int icon_size_arg):
    bus(bus_arg), icon_size(icon_size_arg), scope(bus_arg)
{
    bus.export_object(watcher_path,
                      [this](const Message& call) { return on_call(call); });
    scope.call(tiny::dbus::request_name_call(watcher_name),
               [this](const Message& reply) {
                   owned = tiny::dbus::name_granted(reply);
                   if (owned) {
                       tell("StatusNotifierHostRegistered");
                       return;
                   }
                   const bool failed = reply.type == Message::Type::Error;
                   // a bus that is gone is told by its owner
                   if (on_refused &&
                       reply.error_name != tiny::dbus::error::disconnected) {
                       on_refused(failed ? reply.error_text() : "");
                   }
               });
}

StatusNotifier::~StatusNotifier()
{
    scope.clear();
    entries.clear();
    bus.remove_object(watcher_path);
    bus.release_name(watcher_name);
}

std::vector<const StatusItem*> StatusNotifier::items() const
{
    std::vector<const StatusItem*> rv;
    rv.reserve(entries.size());
    for (const auto& one : entries) {
        rv.push_back(&one->item);
    }
    return rv;
}

StatusNotifier::Entry* StatusNotifier::entry(const std::string& key) const
{
    const auto it = std::find_if(
            entries.begin(), entries.end(),
            [&key](const auto& one) { return one->item.key() == key; });
    return it == entries.end() ? nullptr : it->get();
}

const StatusItem* StatusNotifier::find(const std::string& key) const
{
    const Entry* found = entry(key);
    return found == nullptr ? nullptr : &found->item;
}

Value StatusNotifier::property(const std::string& name) const
{
    if (name == property_names[0]) {
        std::vector<std::string> keys;
        keys.reserve(entries.size());
        for (const auto& one : entries) {
            keys.push_back(one->item.key());
        }
        return Value::strings(keys);
    }
    if (name == property_names[1]) {
        return Value::boolean(true);
    }
    if (name == property_names[2]) {
        return Value::int32(0);
    }
    return {};
}

Message StatusNotifier::on_property_call(const Message& call) const
{
    const std::string& interface = call.arg(0).as_string();
    if (interface == watcher_interface && call.member == "Get") {
        const Value value = property(call.arg(1).as_string());
        if (value.valid()) {
            return Message::reply_to(call, {Value::variant(value)});
        }
    } else if (interface == watcher_interface && call.member == "GetAll") {
        std::vector<std::pair<std::string, Value>> all;
        for (const char* name : property_names) {
            all.emplace_back(name, property(name));
        }
        return Message::reply_to(call, {Value::dictionary(std::move(all))});
    }
    return Message::error_to(call, tiny::dbus::error::invalid_args,
                             "No such property");
}

Message StatusNotifier::on_call(const Message& call)
{
    if (call.interface == properties) {
        return on_property_call(call);
    }
    if (call.interface == "org.freedesktop.DBus.Introspectable" &&
        call.member == "Introspect") {
        return Message::reply_to(call, {Value::string(introspection)});
    }
    if (!call.interface.empty() && call.interface != watcher_interface) {
        return Message::error_to(call, tiny::dbus::error::unknown_method,
                                 "No such interface");
    }
    if (call.member == "RegisterStatusNotifierItem") {
        std::string service;
        std::string path;
        if (!status_item_address(call.arg(0).as_string(), call.sender, service,
                                 path)) {
            return Message::error_to(call, tiny::dbus::error::invalid_args,
                                     "Not a bus name or an object path");
        }
        add(service, path);
        return Message::reply_to(call);
    }
    if (call.member == "RegisterStatusNotifierHost") {
        tell("StatusNotifierHostRegistered");
        return Message::reply_to(call);
    }
    return Message::error_to(call, tiny::dbus::error::unknown_method,
                             "No such method: " + call.member);
}

void StatusNotifier::tell(const char* member, std::vector<Value> args)
{
    bus.send(Message::signal(watcher_path, watcher_interface, member,
                             std::move(args)));
}

void StatusNotifier::add(const std::string& service, const std::string& path)
{
    const std::string key = service + path;
    if (entry(key) != nullptr) {
        refresh(key); // registered again: it may have changed
        return;
    }
    if (entries.size() >= max_items) {
        tiny::error("Too many status icons, %s is not shown", key.c_str());
        return;
    }
    entries.push_back(std::make_unique<Entry>(bus));
    Entry& added = *entries.back();
    added.item.service = service;
    added.item.path = path;
    added.scope.watch_name(service, [this, key](const std::string& owner) {
        if (owner.empty()) {
            remove(key); // the program left the bus
        }
    });
    added.scope.subscribe({service, path, item_interface, "", ""},
                          [this, key](const Message& signal) {
                              on_item_signal(key, signal);
                          });
    added.scope.subscribe({service, path, properties, "PropertiesChanged", ""},
                          [this, key](const Message&) { refresh(key); });
    tell("StatusNotifierItemRegistered", {Value::string(key)});
    refresh(key);
}

void StatusNotifier::remove(const std::string& key)
{
    const auto it = std::find_if(
            entries.begin(), entries.end(),
            [&key](const auto& one) { return one->item.key() == key; });
    if (it == entries.end()) {
        return;
    }
    // a copy: `key` may live in what is destroyed
    // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
    const std::string gone = key;
    entries.erase(it);
    tell("StatusNotifierItemUnregistered", {Value::string(gone)});
    if (on_removed) {
        on_removed(gone);
    }
}

void StatusNotifier::on_item_signal(const std::string& key,
                                    const Message& signal)
{
    Entry* found = entry(key);
    if (found == nullptr) {
        return;
    }
    // the status comes with its signal, some programs have nothing else
    if (signal.member == "NewStatus" && !signal.arg(0).as_string().empty()) {
        found->item.status = signal.arg(0).as_string();
        if (found->item.ready && on_changed) {
            on_changed(found->item);
        }
    }
    refresh(key);
}

void StatusNotifier::refresh(const std::string& key)
{
    Entry* found = entry(key);
    if (found == nullptr) {
        return;
    }
    if (found->asking) { // once more when this answer is there
        found->again = true;
        return;
    }
    Message call =
            Message::call(found->item.service, found->item.path, properties,
                          "GetAll", {Value::string(item_interface)});
    call.no_auto_start = true;
    found->asking = found->scope.call(
            std::move(call), [this, key](const Message& reply) {
                Entry* asked = entry(key);
                if (asked == nullptr) {
                    return;
                }
                asked->asking = false;
                const bool again = asked->again;
                asked->again = false;
                if (reply.type == Message::Type::Return) {
                    read_status_item(reply.arg(0), icon_size, asked->item);
                    if (on_changed) {
                        on_changed(asked->item);
                    }
                }
                if (again) {
                    refresh(key);
                }
            });
}

void StatusNotifier::call_item(const std::string& key, const char* method,
                               std::vector<Value> args,
                               const std::function<void()>& unsupported)
{
    Entry* found = entry(key);
    if (found == nullptr) {
        return;
    }
    Message call = Message::call(found->item.service, found->item.path,
                                 item_interface, method, std::move(args));
    call.no_auto_start = true;
    if (!unsupported) {
        bus.call(std::move(call));
        return;
    }
    found->scope.call(std::move(call), [unsupported](const Message& reply) {
        if (reply.type == Message::Type::Error &&
            reply.error_name != tiny::dbus::error::no_reply) {
            unsupported();
        }
    });
}

void StatusNotifier::activate(const std::string& key, int x, int y,
                              const std::function<void()>& unsupported)
{
    call_item(key, "Activate", {Value::int32(x), Value::int32(y)}, unsupported);
}

void StatusNotifier::secondary_activate(const std::string& key, int x, int y)
{
    call_item(key, "SecondaryActivate", {Value::int32(x), Value::int32(y)},
              nullptr);
}

void StatusNotifier::context_menu(const std::string& key, int x, int y)
{
    call_item(key, "ContextMenu", {Value::int32(x), Value::int32(y)}, nullptr);
}

void StatusNotifier::scroll(const std::string& key, int delta, bool horizontal)
{
    call_item(key, "Scroll",
              {Value::int32(delta),
               Value::string(horizontal ? "horizontal" : "vertical")},
              nullptr);
}

} // namespace tiny::wm
