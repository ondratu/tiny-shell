#include "demo/inhibit.h"

#include <utility>

namespace tiny::demo {

namespace {

using tiny::dbus::Message;
using tiny::dbus::Value;

constexpr const char* service = "org.freedesktop.ScreenSaver";
constexpr const char* object = "/org/freedesktop/ScreenSaver";

constexpr const char* manager = "org.gnome.SessionManager";
constexpr const char* manager_object = "/org/gnome/SessionManager";
//! The flag of `IsInhibited` for the session becoming idle
constexpr uint32_t inhibit_idle = 8;

constexpr const char* look =
        "see whether the screen stays on while nothing is touched";

} // namespace

Inhibit::Inhibit(SessionBus& bus_arg, tiny::Timers& timers_arg, Emit emit_arg):
    session(bus_arg), timers(timers_arg), emit(std::move(emit_arg))
{}

tiny::dbus::Bus* Inhibit::attach(const Done& done)
{
    std::string why;
    tiny::dbus::Bus* bus = session.get(why);
    if (bus == nullptr) {
        done(Result::unsupported(why));
        return nullptr;
    }
    if (busy) {
        done(Result::fail("the command before still waits"));
        return nullptr;
    }
    if (!calls) {
        calls = std::make_unique<tiny::dbus::Scope>(*bus);
        calls->watch_name(service,
                          [this](const std::string& now) { on_owner(now); });
    }
    return bus;
}

void Inhibit::on_owner(const std::string& now)
{
    // an owner that appears is not a new one: the call may have started it
    if (held && !owner.empty() && now != owner) {
        held = false;
        emit("inhibit.lost", Json::object().set("cookie", cookie));
    }
    owner = now;
}

void Inhibit::on(const Args& args, const Done& done)
{
    if (attach(done) == nullptr) {
        return;
    }
    if (held) {
        done(Result::fail("it is inhibited already",
                          Json::object().set("cookie", cookie)));
        return;
    }
    const std::string reason = args.get("reason", "a test of the inhibition");
    // the session manager does not tell whose an inhibition is
    const auto before = [this, reason, done](const Message& answer) {
        take(reason,
             answer.type != Message::Type::Error && answer.arg(0).as_bool(),
             done);
    };
    busy = true;
    if (!ask_manager(before)) {
        take(reason, false, done);
    }
}

bool Inhibit::ask_manager(const tiny::dbus::Bus::Reply& reply)
{
    Message call = Message::call(manager, manager_object, manager,
                                 "IsInhibited", {Value::uint32(inhibit_idle)});
    call.no_auto_start = true;
    return calls->call(std::move(call), reply);
}

void Inhibit::take(const std::string& reason, bool others, const Done& done)
{
    Message call =
            Message::call(service, object, service, "Inhibit",
                          {Value::string("tiny-demo"), Value::string(reason)});
    const auto reply = [this, others, done](const Message& answer) {
        if (answer.type == Message::Type::Error) {
            busy = false;
            done(call_failed(answer, service));
            return;
        }
        if (answer.arg(0).type() != 'u') {
            busy = false;
            done(Result::fail("Inhibit gave no cookie"));
            return;
        }
        cookie = static_cast<uint32_t>(answer.arg(0).as_uint());
        held = true;
        confirm(attempts, others, done);
    };
    if (!calls->call(std::move(call), reply)) {
        busy = false;
        done(Result::error("inhibit on: the reason can't be sent"));
    }
}

bool Inhibit::lost(const Done& done)
{
    std::string why;
    if (session.get(why) == nullptr) {
        held = false;
    } else if (!held) {
        why = "the service that held the inhibition is gone";
    } else {
        return false;
    }
    busy = false;
    done(Result::fail(why, Json::object().set("cookie", cookie)));
    return true;
}

void Inhibit::confirm(int left, bool others, const Done& done)
{
    if (lost(done)) {
        return;
    }
    const auto reply = [this, left, others, done](const Message& answer) {
        if (lost(done)) {
            return;
        }
        const Json data = Json::object().set("cookie", cookie);
        if (answer.type == Message::Type::Error) {
            busy = false;
            done(Result::manual(look, data));
        } else if (answer.arg(0).as_bool()) {
            busy = false;
            const Json seen = Json(data).set("session_manager", true);
            done(others ? Result::manual(std::string("something else inhibited "
                                                     "before: ") +
                                                 look,
                                         seen)
                        : Result::ok(seen));
        } else if (left > 1) {
            timers.after(pause, [this, left, others, done] {
                confirm(left - 1, others, done);
            });
        } else {
            busy = false;
            done(Result::fail(
                    "the session manager says that idleness is not inhibited",
                    Json(data).set("session_manager", false)));
        }
    };
    if (!ask_manager(reply)) {
        busy = false;
        done(Result::manual(look, Json::object().set("cookie", cookie)));
    }
}

void Inhibit::off(const Done& done)
{
    if (attach(done) == nullptr) {
        return;
    }
    if (!held) {
        done(Result::fail("nothing is inhibited"));
        return;
    }
    const auto reply = [this, done](const Message& answer) {
        busy = false;
        if (answer.type == Message::Type::Error) {
            done(call_failed(answer, service));
            return;
        }
        held = false;
        done(Result::ok(Json::object().set("cookie", cookie)));
    };
    busy = calls->call(Message::call(service, object, service, "UnInhibit",
                                     {Value::uint32(cookie)}),
                       reply);
    if (!busy) {
        done(Result::fail("the call can't be sent"));
    }
}

void Inhibit::add_commands(Registry& registry)
{
    registry.add(
            {"inhibit on",
             "Ask that the session does not become idle (screen lock, "
             "display off)",
             {{"reason", "why, for people", false, false}},
             [this](const Args& args, const Done& done) { on(args, done); }});
    registry.add({"inhibit off",
                  "Give the inhibition back",
                  {},
                  [this](const Args&, const Done& done) { off(done); }});
    registry.add({"inhibit state",
                  "Whether this program inhibits now",
                  {},
                  [this](const Args&, const Done& done) {
                      Json data = Json::object().set("inhibited", held);
                      if (held) {
                          data.set("cookie", cookie);
                      }
                      done(Result::ok(std::move(data)));
                  }});
}

} // namespace tiny::demo
