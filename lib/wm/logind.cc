#include "wm/logind.h"

#include <chrono>
#include <utility>

#include "object.h"

namespace tiny::wm {

namespace {

using tiny::dbus::Message;
using tiny::dbus::Value;

constexpr const char* login1 = "org.freedesktop.login1";
constexpr const char* manager_path = "/org/freedesktop/login1";
constexpr const char* manager_interface = "org.freedesktop.login1.Manager";
constexpr const char* session_interface = "org.freedesktop.login1.Session";

//! A password may have to be typed before logind answers
constexpr std::chrono::minutes action_timeout{2};

Message manager_call(const char* member, std::vector<Value> args = {})
{
    return Message::call(login1, manager_path, manager_interface, member,
                         std::move(args));
}

size_t index_of(PowerAction action)
{
    return static_cast<size_t>(action);
}

} // namespace

Logind::Logind(std::unique_ptr<tiny::dbus::Bus> bus_arg,
               std::string session_id_arg, int pid_arg):
    bus(std::move(bus_arg)),
    always(*bus),
    service(*bus),
    session_id(std::move(session_id_arg)),
    pid(pid_arg)
{
    bus->on_closed = [] {
        tiny::error("The system bus is gone, there is no logind");
    };
    always.watch_name(login1,
                      [this](const std::string& now) { on_owner(now); });
    always.subscribe(
            {login1, manager_path, manager_interface, "PrepareForSleep", ""},
            [this](const Message& signal) {
                going_to_sleep = signal.arg(0).as_bool();
                if (!going_to_sleep) {
                    take_delay(); // for the next time
                }
                if (on_sleep) {
                    on_sleep(going_to_sleep);
                }
            });
    // elogind and logind may be started by the bus when somebody wants them
    bus->call(Message::call("org.freedesktop.DBus", "/org/freedesktop/DBus",
                            "org.freedesktop.DBus", "StartServiceByName",
                            {Value::string(login1), Value::uint32(0)}));
}

std::optional<bool> Logind::offers(PowerAction action) const
{
    return offered.at(index_of(action));
}

void Logind::on_owner(const std::string& now)
{
    if (now == owner) {
        return;
    }
    owner = now;
    service.clear();
    session.clear();
    inhibitor.reset(); // of the logind that is gone
    delay_asked = false;
    going_to_sleep = false;
    offered.fill(std::nullopt);
    if (owner.empty()) {
        if (on_changed) {
            on_changed();
        }
        return;
    }
    for (const PowerAction action : power_actions) {
        ask(action);
    }
    find_session(!session_id.empty());
    take_delay();
}

void Logind::ask(PowerAction action)
{
    const std::string member = std::string("Can") + power_method(action);
    service.call(manager_call(member.c_str()),
                 [this, action](const Message& reply) {
                     if (reply.type != Message::Type::Return) {
                         return; // not known: the command is used
                     }
                     // "na": the computer can't; "no": the user may not. The others offer
                     // it, after a password ("challenge") or when what inhibits it is done
                     // ("inhibited" and the like); logind says so when it is asked then
                     const std::string& answer = reply.arg(0).as_string();
                     const bool now = answer != "na" && answer != "no";
                     std::optional<bool>& known = offered.at(index_of(action));
                     if (known == now) {
                         return;
                     }
                     known = now;
                     if (on_changed) {
                         on_changed();
                     }
                 });
}

void Logind::refresh()
{
    if (owner.empty()) {
        return;
    }
    for (const PowerAction action : power_actions) {
        ask(action);
    }
}

void Logind::perform(PowerAction action,
                     const std::function<void(const std::string&)>& failed)
{
    // true: logind may ask for a password (polkit)
    const bool sent = service.call(
            manager_call(power_method(action), {Value::boolean(true)}),
            [failed](const Message& reply) {
                // the bus may be gone before logind answers a shutdown
                if (reply.type == Message::Type::Error &&
                    reply.error_name != tiny::dbus::error::disconnected &&
                    failed) {
                    failed(reply.error_text());
                }
            },
            action_timeout);
    if (!sent && failed) {
        failed("the system bus can't be reached");
    }
}

void Logind::find_session(bool by_id)
{
    Message call =
            by_id ? manager_call("GetSession", {Value::string(session_id)})
                  : manager_call("GetSessionByPID",
                                 {Value::uint32(static_cast<uint32_t>(pid))});
    service.call(std::move(call), [this, by_id](const Message& reply) {
        if (reply.type == Message::Type::Return) {
            follow_session(reply.arg(0).as_string());
        } else if (by_id) {
            find_session(false); // a variable left over from another session
        }
    });
}

void Logind::follow_session(const std::string& path)
{
    if (!tiny::dbus::valid_object_path(path)) {
        return;
    }
    session = path;
    service.subscribe({login1, session, session_interface, "Lock", ""},
                      [this](const Message&) {
                          if (on_lock) {
                              on_lock();
                          }
                      });
    send_locked_hint();
}

void Logind::delay_sleep(bool wanted)
{
    delay_wanted = wanted;
    if (wanted) {
        take_delay();
    } else {
        inhibitor.reset();
    }
}

void Logind::take_delay()
{
    if (!delay_wanted || delay_asked || inhibitor || owner.empty()) {
        return;
    }
    delay_asked = service.call(
            manager_call("Inhibit",
                         {Value::string("sleep"), Value::string("tiny-shell"),
                          Value::string("The screen is locked before the "
                                        "computer sleeps"),
                          Value::string("delay")}),
            [this](const Message& reply) {
                delay_asked = false;
                const auto handle = reply.arg(0).as_descriptor();
                if (reply.type == Message::Type::Return && handle) {
                    // one that comes late must not hold up the sleep
                    if (delay_wanted && !going_to_sleep) {
                        inhibitor = handle;
                    }
                } else if (!told_delay_problem) {
                    told_delay_problem = true;
                    tiny::error("logind does not let the shell delay the sleep "
                                "(%s): the screen may be locked late",
                                reply.error_text().c_str());
                }
            });
}

void Logind::set_locked_hint(bool locked)
{
    if (locked_hint == locked) {
        return;
    }
    locked_hint = locked;
    send_locked_hint();
}

void Logind::send_locked_hint()
{
    if (!session.empty() && locked_hint) {
        bus->call(Message::call(login1, session, session_interface,
                                "SetLockedHint",
                                {Value::boolean(*locked_hint)}));
    }
}

} // namespace tiny::wm
