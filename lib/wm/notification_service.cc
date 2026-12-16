#include "wm/notification_service.h"

#include <algorithm>
#include <climits>
#include <utility>

#include "object.h"
#include "wm/notification_picture.h"

namespace tiny::wm {

namespace {

using tiny::dbus::Message;
using tiny::dbus::Value;

constexpr const char* service_name = "org.freedesktop.Notifications";
constexpr const char* service_path = "/org/freedesktop/Notifications";

constexpr const char* introspection =
        "<!DOCTYPE node PUBLIC \"-//freedesktop//DTD D-BUS Object "
        "Introspection 1.0//EN\" "
        "\"http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd\">\n"
        "<node>\n"
        " <interface name=\"org.freedesktop.Notifications\">\n"
        "  <method name=\"GetCapabilities\">\n"
        "   <arg name=\"capabilities\" type=\"as\" direction=\"out\"/>\n"
        "  </method>\n"
        "  <method name=\"Notify\">\n"
        "   <arg name=\"app_name\" type=\"s\" direction=\"in\"/>\n"
        "   <arg name=\"replaces_id\" type=\"u\" direction=\"in\"/>\n"
        "   <arg name=\"app_icon\" type=\"s\" direction=\"in\"/>\n"
        "   <arg name=\"summary\" type=\"s\" direction=\"in\"/>\n"
        "   <arg name=\"body\" type=\"s\" direction=\"in\"/>\n"
        "   <arg name=\"actions\" type=\"as\" direction=\"in\"/>\n"
        "   <arg name=\"hints\" type=\"a{sv}\" direction=\"in\"/>\n"
        "   <arg name=\"expire_timeout\" type=\"i\" direction=\"in\"/>\n"
        "   <arg name=\"id\" type=\"u\" direction=\"out\"/>\n"
        "  </method>\n"
        "  <method name=\"CloseNotification\">\n"
        "   <arg name=\"id\" type=\"u\" direction=\"in\"/>\n"
        "  </method>\n"
        "  <method name=\"GetServerInformation\">\n"
        "   <arg name=\"name\" type=\"s\" direction=\"out\"/>\n"
        "   <arg name=\"vendor\" type=\"s\" direction=\"out\"/>\n"
        "   <arg name=\"version\" type=\"s\" direction=\"out\"/>\n"
        "   <arg name=\"spec_version\" type=\"s\" direction=\"out\"/>\n"
        "  </method>\n"
        "  <signal name=\"NotificationClosed\">\n"
        "   <arg name=\"id\" type=\"u\"/>\n"
        "   <arg name=\"reason\" type=\"u\"/>\n"
        "  </signal>\n"
        "  <signal name=\"ActionInvoked\">\n"
        "   <arg name=\"id\" type=\"u\"/>\n"
        "   <arg name=\"action_key\" type=\"s\"/>\n"
        "  </signal>\n"
        "  <signal name=\"ActivationToken\">\n"
        "   <arg name=\"id\" type=\"u\"/>\n"
        "   <arg name=\"activation_token\" type=\"s\"/>\n"
        "  </signal>\n"
        " </interface>\n"
        "</node>\n";

bool is_array_of(const Value& value, const char* element)
{
    return value.type() == 'a' && value.element() == element;
}

bool is_integer(const Value& value)
{
    const char type = value.type();
    return type == 'y' || type == 'n' || type == 'q' || type == 'i' ||
           type == 'u' || type == 'x' || type == 't';
}

Urgency urgency_of(const Value& hints)
{
    const Value& hint = hints.lookup("urgency");
    if (!is_integer(hint)) {
        return Urgency::Normal;
    }
    switch (hint.as_int(1)) {
        case 0:
            return Urgency::Low;
        case 2:
            return Urgency::Critical;
        default:
            return Urgency::Normal;
    }
}

//! The hint is the name of a file of a menu: no path, no `.desktop`
std::string desktop_entry_of(const Value& hints)
{
    const Value& hint = hints.lookup("desktop-entry");
    if (hint.type() != 's') {
        return {};
    }
    std::string name = clean_text(
            hint.as_string(), notification_limit::desktop_entry, false, true);
    name = std::string(without_desktop_suffix(name));
    return name.find('/') == std::string::npos ? name : std::string();
}

//! The hint `image-data` is `(iiibiiay)`; a picture that is wrong is none
image::Image image_of(const Value& hints)
{
    const Value& hint = hints.lookup("image-data");
    if (hint.type() != '(' || hint.items().size() != 7) {
        return {};
    }
    const Value& data = hint.at(6);
    const bool right_types = is_integer(hint.at(0)) && is_integer(hint.at(1)) &&
                             is_integer(hint.at(2)) &&
                             hint.at(3).type() == 'b' &&
                             is_integer(hint.at(4)) && is_integer(hint.at(5)) &&
                             data.type() == 'a' && data.element() == "y";
    if (!right_types) {
        return {};
    }
    // a number out of `int` is no picture
    const auto number = [&hint](size_t index) {
        const long long value = hint.at(index).as_int();
        return value < INT_MIN || value > INT_MAX ? -1
                                                  : static_cast<int>(value);
    };
    auto picture = notification_image_data(number(0), number(1), number(2),
                                           hint.at(3).as_bool(), number(4),
                                           number(5), data.as_bytes());
    return picture ? std::move(*picture) : image::Image();
}

std::vector<NotificationAction> actions_of(const Value& list)
{
    std::vector<NotificationAction> rv;
    const auto& items = list.items();
    for (size_t i = 0;
         i + 1 < items.size() && rv.size() < notification_limit::actions;
         i += 2) {
        NotificationAction action;
        action.key = clean_text(items[i].as_string(),
                                notification_limit::action_key, false, true);
        action.label =
                clean_text(items[i + 1].as_string(),
                           notification_limit::action_label, false, true);
        if (!action.key.empty()) {
            rv.push_back(std::move(action));
        }
    }
    return rv;
}

} // namespace

NotificationService::NotificationService(
        std::shared_ptr<tiny::dbus::Bus> bus_arg, tiny::Timers& timers_arg,
        std::string version_arg):
    bus(std::move(bus_arg)),
    timers(timers_arg),
    scope(*bus),
    version(std::move(version_arg))
{
    notifications.on_closed = [this](const Notification& note,
                                     CloseReason reason) {
        tell(note.sender, "NotificationClosed",
             {Value::uint32(note.id),
              Value::uint32(static_cast<uint32_t>(reason))});
    };
    notifications.on_changed = [this] {
        schedule();
        if (on_changed) {
            on_changed();
        }
    };
    bus->export_object(service_path,
                       [this](const Message& call) { return on_call(call); });
    scope.call(tiny::dbus::request_name_call(service_name),
               [](const Message& reply) {
                   // a bus that is gone is told by its owner
                   if (tiny::dbus::name_granted(reply) ||
                       reply.error_name == tiny::dbus::error::disconnected) {
                       return;
                   }
                   tiny::error("Can't be %s (another notification daemon "
                               "runs?), the notifications of programs are "
                               "not shown",
                               service_name);
               });
}

NotificationService::~NotificationService()
{
    scope.clear();
    timers.cancel(timer);
    notifications.on_closed = nullptr;
    notifications.on_changed = nullptr;
    bus->remove_object(service_path);
    bus->release_name(service_name);
}

void NotificationService::tell(const std::string& sender, const char* member,
                               std::vector<Value> args)
{
    if (sender.empty()) {
        return;
    }
    Message signal = Message::signal(service_path, service_name, member,
                                     std::move(args));
    signal.destination = sender;
    bus->send(signal);
}

void NotificationService::schedule()
{
    timers.cancel(timer);
    timer = 0;
    const auto next = notifications.next_expiry();
    if (!next) {
        return;
    }
    const auto current = now();
    const auto delay = *next > current
                               ? std::chrono::ceil<std::chrono::milliseconds>(
                                         *next - current)
                               : std::chrono::milliseconds(0);
    timer = timers.after(delay, [this] {
        timer = 0;
        notifications.expire(now());
        // a popup that is not over yet (the clock is a bit early) waits again
        schedule();
    });
}

bool NotificationService::invoke(uint32_t id, const std::string& key,
                                 const std::string& token)
{
    const NotificationStore::Entry* entry = notifications.find(id);
    if (entry == nullptr) {
        return false;
    }
    const auto& actions = entry->notification.actions;
    const bool known = key == NotificationCenter::default_action ||
                       std::any_of(actions.begin(), actions.end(),
                                   [&key](const NotificationAction& action) {
                                       return action.key == key;
                                   });
    if (!known) {
        return false;
    }
    if (!token.empty()) {
        tell(entry->notification.sender, "ActivationToken",
             {Value::uint32(id), Value::string(token)});
    }
    tell(entry->notification.sender, "ActionInvoked",
         {Value::uint32(id), Value::string(key)});
    notifications.close(id, CloseReason::Dismissed);
    return true;
}

Message NotificationService::on_call(const Message& call)
{
    if (call.interface == "org.freedesktop.DBus.Introspectable" &&
        call.member == "Introspect") {
        return Message::reply_to(call, {Value::string(introspection)});
    }
    if (call.interface.empty() || call.interface == service_name) {
        if (call.member == "Notify") {
            return notify(call);
        }
        if (call.member == "CloseNotification") {
            return close_notification(call);
        }
        if (call.member == "GetCapabilities") {
            return Message::reply_to(
                    call, {Value::strings({"actions", "body", "icon-static",
                                           "persistence"})});
        }
        if (call.member == "GetServerInformation") {
            return Message::reply_to(call, {Value::string("tiny-shell"),
                                            Value::string("tiny-shell"),
                                            Value::string(version),
                                            Value::string("1.2")});
        }
    }
    return Message::error_to(call, tiny::dbus::error::unknown_method,
                             "No such method: " + call.member);
}

Message NotificationService::notify(const Message& call)
{
    const bool right_types =
            call.arg(0).type() == 's' && call.arg(1).type() == 'u' &&
            call.arg(2).type() == 's' && call.arg(3).type() == 's' &&
            call.arg(4).type() == 's' && is_array_of(call.arg(5), "s") &&
            is_array_of(call.arg(6), "{sv}") && call.arg(7).type() == 'i';
    // the program is told by its name on the bus: without it nothing can be
    // sent back
    if (!right_types || call.sender.empty()) {
        return Message::error_to(call, tiny::dbus::error::invalid_args,
                                 "Notify takes susssasa{sv}i");
    }
    Notification note;
    note.sender = call.sender;
    note.app_name = clean_text(call.arg(0).as_string(),
                               notification_limit::app_name, false, true);
    note.icon = clean_text(call.arg(2).as_string(), notification_limit::icon,
                           false, true);
    note.desktop_entry = desktop_entry_of(call.arg(6));
    note.summary = clean_text(call.arg(3).as_string(),
                              notification_limit::summary, false, true);
    note.body =
            clean_text(call.arg(4).as_string(), notification_limit::body, true);
    note.image = image_of(call.arg(6));
    note.actions = actions_of(call.arg(5));
    note.urgency = urgency_of(call.arg(6));
    const Value& transient = call.arg(6).lookup("transient");
    note.transient = transient.type() == 'b' && transient.as_bool();
    note.timeout = notification_timeout(call.arg(7).as_int(), note.urgency);
    note.received = std::chrono::system_clock::now();
    const uint32_t id = notifications.add(
            std::move(note), static_cast<uint32_t>(call.arg(1).as_uint()),
            now());
    return Message::reply_to(call, {Value::uint32(id)});
}

Message NotificationService::close_notification(const Message& call)
{
    if (call.arg(0).type() != 'u') {
        return Message::error_to(call, tiny::dbus::error::invalid_args,
                                 "CloseNotification takes a number");
    }
    // of a program that sends no name nothing is closed: it has none
    if (call.sender.empty() ||
        !notifications.close(static_cast<uint32_t>(call.arg(0).as_uint()),
                             CloseReason::Closed, call.sender)) {
        return Message::error_to(call, tiny::dbus::error::invalid_args,
                                 "No such notification of yours");
    }
    return Message::reply_to(call);
}

} // namespace tiny::wm
