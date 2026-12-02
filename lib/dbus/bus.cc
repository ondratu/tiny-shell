#include "dbus/bus.h"

#include <utility>

namespace tiny::dbus {

namespace {

constexpr const char* bus_name = "org.freedesktop.DBus";
constexpr const char* bus_path = "/org/freedesktop/DBus";

//! `RequestName`: fail at once instead of waiting in the queue
constexpr uint32_t do_not_queue = 4;
constexpr uint64_t primary_owner = 1;
constexpr uint64_t already_owner = 4;

//! A sender that the bus writes into the signals as it is: a unique name, or
//! the bus itself. Another name has an owner that has to be looked up.
bool needs_owner(const std::string& sender)
{
    return !sender.empty() && sender.front() != ':' && sender != bus_name;
}

Message lost(const char* name)
{
    Message rv;
    rv.type = Message::Type::Error;
    rv.error_name = name;
    return rv;
}

} // namespace

Bus::Bus(std::unique_ptr<Transport> transport_arg, tiny::Timers& timers_arg):
    transport(std::move(transport_arg)), timers(timers_arg)
{
    transport->on_message = [this](const Message& message) {
        on_message(message);
    };
    transport->on_closed = [this] { on_closed_transport(); };
    const Id hello = call(bus_call("Hello", {}), [this](const Message& reply) {
        if (reply.type == Message::Type::Return) {
            name = reply.arg(0).as_string();
        } else {
            on_closed_transport(); // nothing works without it
        }
    });
    open = hello != 0;
}

Bus::~Bus()
{
    transport->on_message = nullptr;
    transport->on_closed = nullptr;
    for (const auto& item : pending) {
        timers.cancel(item.second.timer);
    }
    for (const tiny::Timers::Id timer : later) {
        timers.cancel(timer);
    }
}

Message Bus::bus_call(const char* member, std::vector<Value> args) const
{
    return Message::call(bus_name, bus_path, bus_name, member, std::move(args));
}

Bus::Id Bus::call(Message message, Reply reply,
                  std::chrono::milliseconds timeout)
{
    if (!open) {
        return 0;
    }
    message.no_reply = !reply;
    const uint32_t serial = transport->send(message);
    if (serial == 0) {
        return 0;
    }
    const Id id = next_id++;
    if (reply) {
        const tiny::Timers::Id timer = timers.after(timeout, [this, id] {
            const auto it = pending.find(id);
            if (it == pending.end()) {
                return;
            }
            const Reply function = std::move(it->second.reply);
            cancel(id);
            function(lost(error::no_reply));
        });
        pending[id] = {std::move(reply), timer};
        serials[serial] = id;
    }
    return id;
}

void Bus::cancel(Id id)
{
    const auto it = pending.find(id);
    if (it == pending.end()) {
        return;
    }
    timers.cancel(it->second.timer);
    pending.erase(it);
    for (auto serial = serials.begin(); serial != serials.end(); ++serial) {
        if (serial->second == id) {
            serials.erase(serial);
            break;
        }
    }
}

bool Bus::send(const Message& message)
{
    return open && transport->send(message) != 0;
}

// a watch of a name subscribes the signal of the bus, whose sender needs no
// watch: the recursion ends there
// NOLINTBEGIN(misc-no-recursion)
Bus::Id Bus::subscribe(const Match& match, Handler handler)
{
    const Id id = next_id++;
    Subscription subscription{match, std::move(handler), false, 0};
    if (needs_owner(match.sender)) {
        subscription.follows_owner = true;
        subscription.owner_watch =
                watch_name(match.sender, [](const std::string&) {});
    }
    subscriptions.emplace(id, std::move(subscription));
    call(bus_call("AddMatch", {Value::string(match_rule(match))}));
    return id;
}

void Bus::unsubscribe(Id id)
{
    const auto it = subscriptions.find(id);
    if (it == subscriptions.end()) {
        return;
    }
    const Subscription subscription = std::move(it->second);
    subscriptions.erase(it);
    call(bus_call("RemoveMatch",
                  {Value::string(match_rule(subscription.match))}));
    if (subscription.follows_owner) {
        unwatch_name(subscription.owner_watch);
    }
}

Bus::Id Bus::watch_name(const std::string& watched, Owner changed)
{
    const Id id = next_id++;
    watchers[id] = {watched, std::move(changed)};
    const bool first = names.count(watched) == 0;
    names[watched].watchers.insert(id);
    if (!first) {
        if (names[watched].known) {
            tell_later(id);
        }
        return id;
    }
    const Id signal = subscribe(
            {bus_name, bus_path, bus_name, "NameOwnerChanged", watched},
            [this, watched](const Message& message) {
                set_owner(watched, message.arg(2).as_string());
            });
    const Id query =
            call(bus_call("GetNameOwner", {Value::string(watched)}),
                 [this, watched](const Message& reply) {
                     const auto it = names.find(watched);
                     if (it == names.end()) {
                         return;
                     }
                     it->second.query = 0;
                     set_owner(watched, reply.type == Message::Type::Return
                                                ? reply.arg(0).as_string()
                                                : std::string());
                 });
    names[watched].signal = signal;
    names[watched].query = query;
    return id;
}

void Bus::unwatch_name(Id id)
{
    const auto it = watchers.find(id);
    if (it == watchers.end()) {
        return;
    }
    const std::string watched = it->second.name;
    watchers.erase(it);
    const auto entry = names.find(watched);
    if (entry == names.end()) {
        return;
    }
    entry->second.watchers.erase(id);
    if (!entry->second.watchers.empty()) {
        return;
    }
    const Id signal = entry->second.signal;
    const Id query = entry->second.query;
    names.erase(entry);
    cancel(query);
    unsubscribe(signal);
}

// NOLINTEND(misc-no-recursion)

void Bus::set_owner(const std::string& watched, const std::string& owner)
{
    const auto it = names.find(watched);
    if (it == names.end() || (it->second.known && it->second.owner == owner)) {
        return;
    }
    it->second.known = true;
    it->second.owner = owner;
    const std::set<Id> told = it->second.watchers; // they may unwatch
    for (const Id id : told) {
        const auto watcher = watchers.find(id);
        const auto entry = names.find(watched);
        if (watcher != watchers.end() && entry != names.end()) {
            // copies: the function may end the watch and its name
            const Owner function = watcher->second.changed;
            const std::string now = entry->second.owner;
            function(now);
        }
    }
}

void Bus::tell_later(Id id)
{
    const auto timer = std::make_shared<tiny::Timers::Id>(0);
    *timer = timers.after(std::chrono::milliseconds(0), [this, id, timer] {
        later.erase(*timer);
        const auto watcher = watchers.find(id);
        if (watcher == watchers.end()) {
            return;
        }
        const auto entry = names.find(watcher->second.name);
        if (entry == names.end()) {
            return;
        }
        const std::string owner = entry->second.owner;
        const Owner function = watcher->second.changed;
        function(owner);
    });
    later.insert(*timer);
}

void Bus::request_name(const std::string& wanted,
                       const std::function<void(bool owned)>& done)
{
    const Id id =
            call(bus_call("RequestName",
                          {Value::string(wanted), Value::uint32(do_not_queue)}),
                 [done](const Message& reply) {
                     const uint64_t result = reply.arg(0).as_uint();
                     done(reply.type == Message::Type::Return &&
                          (result == primary_owner || result == already_owner));
                 });
    if (id == 0) { // a name that can't be sent: say so from the loop
        const auto timer = std::make_shared<tiny::Timers::Id>(0);
        *timer =
                timers.after(std::chrono::milliseconds(0), [this, done, timer] {
                    later.erase(*timer);
                    done(false);
                });
        later.insert(*timer);
    }
}

void Bus::release_name(const std::string& owned)
{
    call(bus_call("ReleaseName", {Value::string(owned)}));
}

void Bus::export_object(const std::string& path, Method method)
{
    objects[path] = std::move(method);
}

void Bus::remove_object(const std::string& path)
{
    objects.erase(path);
}

void Bus::on_message(const Message& message)
{
    switch (message.type) {
        case Message::Type::Return:
        case Message::Type::Error:
            on_reply(message);
            break;
        case Message::Type::Signal:
            on_signal(message);
            break;
        case Message::Type::Call:
            on_call(message);
            break;
        case Message::Type::Invalid:
            break;
    }
}

void Bus::on_reply(const Message& message)
{
    const auto serial = serials.find(message.reply_serial);
    if (serial == serials.end()) {
        return; // cancelled, too late, or not asked for
    }
    const auto it = pending.find(serial->second);
    serials.erase(serial);
    if (it == pending.end()) {
        return;
    }
    const Reply function = std::move(it->second.reply);
    timers.cancel(it->second.timer);
    pending.erase(it);
    function(message);
}

bool Bus::accepts(const Subscription& subscription, const Message& signal) const
{
    if (!matches(subscription.match, signal)) {
        return false;
    }
    const std::string& sender = subscription.match.sender;
    if (sender.empty()) {
        return true;
    }
    if (!subscription.follows_owner) {
        return signal.sender == sender;
    }
    const auto entry = names.find(sender);
    return entry != names.end() && !entry->second.owner.empty() &&
           signal.sender == entry->second.owner;
}

void Bus::on_signal(const Message& message)
{
    std::vector<Id> ids;
    ids.reserve(subscriptions.size());
    for (const auto& item : subscriptions) {
        ids.push_back(item.first);
    }
    for (const Id id : ids) {
        const auto it = subscriptions.find(id);
        if (it == subscriptions.end() || !accepts(it->second, message)) {
            continue; // removed by a handler called before, or not wanted
        }
        const Handler handler = it->second.handler; // it may remove itself
        handler(message);
    }
}

void Bus::on_call(const Message& message)
{
    const auto it = objects.find(message.path);
    Message reply;
    if (it == objects.end()) {
        reply = Message::error_to(message, error::unknown_object,
                                  "No such object: " + message.path);
    } else {
        const Method method = it->second; // it may remove its object
        reply = method(message);
    }
    if (!message.no_reply) {
        send(reply);
    }
}

void Bus::on_closed_transport()
{
    if (!open) {
        return;
    }
    open = false;
    // one at a time: a function may cancel the other calls
    while (!pending.empty()) {
        const Id id = pending.begin()->first;
        const Reply function = std::move(pending.begin()->second.reply);
        cancel(id);
        function(lost(error::disconnected));
    }
    std::vector<std::string> watched;
    watched.reserve(names.size());
    for (const auto& item : names) {
        watched.push_back(item.first);
    }
    for (const std::string& one : watched) {
        set_owner(one, std::string());
    }
    if (on_closed) {
        on_closed();
    }
}

bool Scope::call(Message message, Bus::Reply reply,
                 std::chrono::milliseconds timeout)
{
    const auto id = std::make_shared<Bus::Id>(0);
    *id = bus.call(
            std::move(message),
            [this, id, function = std::move(reply)](const Message& answer) {
                calls.erase(*id);
                if (function) {
                    function(answer); // it may destroy the scope
                }
            },
            timeout);
    if (*id == 0) {
        return false;
    }
    calls.insert(*id);
    return true;
}

void Scope::subscribe(const Match& match, Bus::Handler handler)
{
    signals.push_back(bus.subscribe(match, std::move(handler)));
}

void Scope::watch_name(const std::string& name, Bus::Owner changed)
{
    watches.push_back(bus.watch_name(name, std::move(changed)));
}

void Scope::clear()
{
    for (const Bus::Id id : calls) {
        bus.cancel(id);
    }
    calls.clear();
    for (const Bus::Id id : signals) {
        bus.unsubscribe(id);
    }
    signals.clear();
    for (const Bus::Id id : watches) {
        bus.unwatch_name(id);
    }
    watches.clear();
}

} // namespace tiny::dbus
