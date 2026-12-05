#include "demo/notifications.h"

#include <cerrno>
#include <cstdlib>
#include <limits>
#include <optional>
#include <utility>

namespace tiny::demo {

namespace {

using tiny::dbus::Message;
using tiny::dbus::Value;

constexpr const char* service = "org.freedesktop.Notifications";
constexpr const char* object = "/org/freedesktop/Notifications";

//! The reason of `NotificationClosed` after `CloseNotification`
constexpr uint32_t closed_by_call = 3;

const char* reason_name(uint32_t reason)
{
    switch (reason) {
        case 1:
            return "expired";
        case 2:
            return "dismissed";
        case closed_by_call:
            return "closed";
        default:
            return "undefined";
    }
}

Message method(const char* member, std::vector<Value> args = {})
{
    return Message::call(service, object, service, member, std::move(args));
}

//! "key:Label,key2:Label2" as the pairs of the specification; nothing when it
//! is not that
std::optional<std::vector<std::string>> action_list(const std::string& text)
{
    std::vector<std::string> rv;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find(',', at);
        end = end == std::string::npos ? text.size() : end;
        const std::string one = text.substr(at, end - at);
        const size_t colon = one.find(':');
        if (colon == std::string::npos || colon == 0) {
            return std::nullopt;
        }
        rv.push_back(one.substr(0, colon));
        rv.push_back(one.substr(colon + 1));
        at = end + 1;
    }
    return rv;
}

//! The urgency of the specification, -1 for a word that is none
int urgency_value(const std::string& name)
{
    if (name == "low") {
        return 0;
    }
    if (name == "normal") {
        return 1;
    }
    return name == "critical" ? 2 : -1;
}

//! An id of a notification; "last" is 0 here
std::optional<uint32_t> id_value(const Args& args, const std::string& name)
{
    const std::string text = args.get(name, "last");
    if (text == "last") {
        return 0;
    }
    // all of uint32, which a `long` need not hold
    if (text.empty() || text.size() > 10 ||
        text.find_first_not_of("0123456789") != std::string::npos) {
        return std::nullopt;
    }
    const unsigned long long id = std::strtoull(text.c_str(), nullptr, 10);
    if (id == 0 || id > std::numeric_limits<uint32_t>::max()) {
        return std::nullopt;
    }
    return static_cast<uint32_t>(id);
}

std::string check_send(const Args& args)
{
    if (args.has("urgency") && urgency_value(args.get("urgency")) < 0) {
        return "urgency is low, normal or critical";
    }
    if (!args.integer("timeout", -1, -1, std::numeric_limits<int32_t>::max())) {
        return "timeout is -1, 0 or milliseconds";
    }
    if (!action_list(args.get("actions"))) {
        return "actions are key:Label,key:Label";
    }
    if (args.has("replace") && !id_value(args, "replace")) {
        return "replace is an id or \"last\"";
    }
    if (!args.flag("transient", false)) {
        return "transient is 0 or 1";
    }
    return "";
}

} // namespace

Notifications::Notifications(SessionBus& bus_arg, tiny::Timers& timers_arg,
                             Emit emit_arg):
    session(bus_arg), timers(timers_arg), emit(std::move(emit_arg))
{}

tiny::dbus::Bus* Notifications::attach(const Done& done)
{
    std::string why;
    tiny::dbus::Bus* bus = session.get(why);
    if (bus == nullptr) {
        done(Result::unsupported(why));
        return nullptr;
    }
    if (!calls) {
        calls = std::make_unique<tiny::dbus::Scope>(*bus);
        calls->subscribe({service, object, service, "", ""},
                         [this](const Message& signal) { on_signal(signal); });
        calls->watch_name(service,
                          [this](const std::string& now) { on_owner(now); });
    }
    return bus;
}

void Notifications::send(const Args& args, const Done& done)
{
    if (attach(done) == nullptr) {
        return;
    }
    uint32_t replaces = 0;
    if (args.has("replace")) {
        replaces = id_value(args, "replace").value_or(0);
        replaces = replaces == 0 ? last : replaces;
        if (replaces == 0) {
            done(Result::fail("no notification was sent that could be "
                              "replaced"));
            return;
        }
    }
    std::vector<std::pair<std::string, Value>> hints;
    if (args.has("urgency")) {
        hints.emplace_back("urgency",
                           Value::byte(static_cast<uint8_t>(
                                   urgency_value(args.get("urgency")))));
    }
    if (args.has("category")) {
        hints.emplace_back("category", Value::string(args.get("category")));
    }
    if (args.flag("transient", false).value_or(false)) {
        hints.emplace_back("transient", Value::boolean(true));
    }
    const auto timeout = static_cast<int32_t>(
            args.integer("timeout", -1, -1, std::numeric_limits<int32_t>::max())
                    .value_or(-1));
    Message call = method(
            "Notify",
            {Value::string(args.get("app", "tiny-demo")),
             Value::uint32(replaces), Value::string(args.get("icon")),
             Value::string(args.get("summary")),
             Value::string(args.get("body")),
             Value::strings(action_list(args.get("actions"))
                                    .value_or(std::vector<std::string>())),
             Value::dictionary(std::move(hints)), Value::int32(timeout)});
    const auto reply = [this, replaces, done](const Message& answer) {
        if (answer.type == Message::Type::Error) {
            answered(0);
            done(call_failed(answer, service));
            return;
        }
        const auto id = static_cast<uint32_t>(answer.arg(0).as_uint());
        const Json data = Json::object().set("id", id);
        answered(id);
        if (id == 0) {
            done(Result::fail("the server gave the id 0", data));
        } else if (replaces != 0 && id != replaces) {
            done(Result::fail("a replaced notification keeps its id", data));
        } else {
            done(Result::ok(data));
        }
    };
    ++sending;
    if (!calls->call(std::move(call), reply)) {
        --sending;
        done(Result::error("notify send: the texts can't be sent"));
    }
}

void Notifications::answered(uint32_t id)
{
    --sending;
    std::vector<Message> now;
    if (id != 0) {
        // also a wrong one: there is a notification of ours with it
        last = id;
        sent.insert(id);
        closed.erase(id);
        for (const Message& signal : early) {
            if (signal.arg(0).as_uint() == id) {
                now.push_back(signal);
            }
        }
    }
    if (sending == 0) {
        early.clear();
    }
    for (const Message& signal : now) {
        on_signal(signal);
    }
}

void Notifications::on_owner(const std::string& now)
{
    const bool gone = !owner.empty() && now != owner;
    owner = now;
    if (!gone) {
        return;
    }
    sent.clear();
    closed.clear();
    early.clear();
    last = 0;
    std::vector<uint32_t> waiting;
    waiting.reserve(closings.size());
    for (const auto& one : closings) {
        waiting.push_back(one.first);
    }
    for (const uint32_t id : waiting) {
        end_close(id, Result::fail("the notification server is gone",
                                   Json::object().set("id", id)));
    }
}

void Notifications::close(const Args& args, const Done& done)
{
    if (attach(done) == nullptr) {
        return;
    }
    uint32_t id = id_value(args, "id").value_or(0);
    id = id == 0 ? last : id;
    if (id == 0) {
        done(Result::fail("no notification was sent"));
        return;
    }
    if (closings.count(id) != 0) {
        done(Result::fail("the notification is being closed"));
        return;
    }
    closed.erase(id);
    Closing& closing_now = closings[id];
    closing_now.done = done;
    // also the signal of an id that was given is wanted, while this waits
    closing_now.borrowed = sent.insert(id).second;
    const auto reply = [this, id](const Message& answer) {
        if (answer.type == Message::Type::Error) {
            end_close(id, call_failed(answer, service));
            return;
        }
        const auto it = closings.find(id);
        if (it == closings.end()) {
            return;
        }
        it->second.replied = true;
        it->second.timer = timers.after(closing, [this, id] {
            end_close(id, Result::fail("no NotificationClosed came",
                                       Json::object().set("id", id)));
        });
        finish_close(id);
    };
    if (!calls->call(method("CloseNotification", {Value::uint32(id)}), reply)) {
        end_close(id, Result::fail("the call can't be sent"));
    }
}

//! Both the reply and the signal are there, in any order
void Notifications::finish_close(uint32_t id)
{
    const auto waiting = closings.find(id);
    const auto reason = closed.find(id);
    if (waiting == closings.end() || !waiting->second.replied ||
        reason == closed.end()) {
        return;
    }
    const Json data =
            Json::object().set("id", id).set("reason", reason->second);
    end_close(id, reason->second == closed_by_call
                          ? Result::ok(data)
                          : Result::fail("NotificationClosed has not the "
                                         "reason 3 (closed by a call)",
                                         data));
}

void Notifications::end_close(uint32_t id, const Result& result)
{
    const auto it = closings.find(id);
    if (it == closings.end()) {
        return;
    }
    if (it->second.borrowed) {
        sent.erase(id);
    }
    const Done done = std::move(it->second.done);
    timers.cancel(it->second.timer);
    closings.erase(it);
    done(result);
}

void Notifications::capabilities(const Done& done)
{
    if (attach(done) == nullptr) {
        return;
    }
    const auto reply = [this, done](const Message& answer) {
        if (answer.type == Message::Type::Error) {
            done(call_failed(answer, service));
            return;
        }
        std::vector<std::string> names;
        for (const Value& item : answer.arg(0).items()) {
            names.push_back(item.as_string());
        }
        const auto info = [done, names](const Message& server) {
            if (server.type == Message::Type::Error) {
                done(call_failed(server, service));
                return;
            }
            done(Result::ok(
                    Json::object()
                            .set("capabilities", Json::strings(names))
                            .set("name", server.arg(0).as_string())
                            .set("vendor", server.arg(1).as_string())
                            .set("version", server.arg(2).as_string())
                            .set("spec_version", server.arg(3).as_string())));
        };
        if (!calls->call(method("GetServerInformation"), info)) {
            done(Result::fail("the call can't be sent"));
        }
    };
    if (!calls->call(method("GetCapabilities"), reply)) {
        done(Result::fail("the call can't be sent"));
    }
}

void Notifications::on_signal(const Message& signal)
{
    const auto id = static_cast<uint32_t>(signal.arg(0).as_uint());
    if (sent.count(id) == 0) {
        if (sending > 0) {
            early.push_back(signal); // it may be one that is being sent
        }
        return; // of another program
    }
    Json data = Json::object().set("id", id);
    if (signal.member == "NotificationClosed") {
        const auto reason = static_cast<uint32_t>(signal.arg(1).as_uint());
        sent.erase(id);
        closed[id] = reason;
        emit("notification.closed",
             data.set("reason", reason).set("why", reason_name(reason)));
        finish_close(id);
    } else if (signal.member == "ActionInvoked") {
        emit("notification.action",
             data.set("action", signal.arg(1).as_string()));
    } else if (signal.member == "ActivationToken") {
        emit("notification.token",
             data.set("token", signal.arg(1).as_string()));
    }
}

void Notifications::add_commands(Registry& registry)
{
    registry.add(
            {"notify send",
             "Send a notification; whether it is shown is for a person to see",
             {{"summary", "the title", true, true},
              {"body", "the text below it", false, false},
              {"icon", "a name of an icon or a path", false, false},
              {"app", "the name of the sender (tiny-demo)", false, false},
              {"urgency", "low, normal or critical", false, false},
              {"category", "e.g. im.received", false, false},
              {"transient", "1: not to be kept", false, false},
              {"timeout", "ms, 0 never, -1 as the server likes", false, false},
              {"actions", "key:Label,key:Label", false, false},
              {"replace", "the id to replace, or \"last\"", false, false}},
             [this](const Args& args, const Done& done) { send(args, done); },
             check_send});
    registry.add(
            {"notify close",
             "Close a notification and wait for NotificationClosed",
             {{"id", "the id, or \"last\" (the default)", false, true}},
             [this](const Args& args, const Done& done) { close(args, done); },
             [](const Args& args) {
                 return id_value(args, "id") ? ""
                                             : "id is a number or "
                                               "\"last\"";
             }});
    registry.add(
            {"notify caps",
             "What the notification server says about itself",
             {},
             [this](const Args&, const Done& done) { capabilities(done); }});
}

} // namespace tiny::demo
