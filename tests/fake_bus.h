#pragma once

// A bus without a daemon: what a Bus sends is kept, the calls are answered by
// the functions of the test, and signals and calls are put in by hand.

#include <algorithm>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "dbus/bus.h"
#include "timers.h"

class FakeDaemon {
  public:
    using Message = tiny::dbus::Message;
    using Value = tiny::dbus::Value;
    using Answer = std::function<std::optional<Message>(const Message&)>;

    //! The unique name that the connection gets
    static constexpr const char* own_name = ":1.7";

    ~FakeDaemon()
    {
        if (link != nullptr) {
            link->daemon = nullptr;
        }
    }

    //! The connection of the test; `timers` run in `pump()`
    std::unique_ptr<tiny::dbus::Bus> connect(tiny::Timers& timers_arg)
    {
        timers = &timers_arg;
        auto transport = std::make_unique<Link>(this);
        link = transport.get();
        return std::make_unique<tiny::dbus::Bus>(std::move(transport),
                                                 timers_arg);
    }

    //! Whether the connection of the test is still there (its bus is not
    //! destroyed)
    bool has_connection() const { return link != nullptr; }

    //! Answer the calls of `member` with these arguments
    void answer(const std::string& member, const std::vector<Value>& args)
    {
        methods[member] = [args](const Message& call) {
            return Message::reply_to(call, args);
        };
    }

    void fail(const std::string& member, const std::string& name,
              const std::string& text = "no")
    {
        methods[member] = [name, text](const Message& call) {
            return Message::error_to(call, name, text);
        };
    }

    void on(const std::string& member, Answer function)
    {
        methods[member] = std::move(function);
    }

    //! The calls of `member` are not answered (the test answers by hand)
    void ignore(const std::string& member)
    {
        methods[member] = [](const Message&) -> std::optional<Message> {
            return std::nullopt;
        };
    }

    //! Take what was sent, answer it, and run the timers that are due
    void pump()
    {
        for (int round = 0; round < 100; ++round) {
            const size_t before = served;
            while (served < sent.size()) {
                const Message message = sent[served++]; // `sent` may grow
                serve(message);
            }
            const int ran = timers != nullptr ? timers->run_due() : 0;
            if (before == served && ran == 0) {
                return;
            }
        }
    }

    //! A signal comes from `sender`
    void signal(const std::string& sender, const std::string& path,
                const std::string& interface, const std::string& member,
                std::vector<Value> args = {})
    {
        Message message =
                Message::signal(path, interface, member, std::move(args));
        message.sender = sender;
        deliver(message);
    }

    //! A name gets an owner (or loses it with ""), the bus tells it
    void set_owner(const std::string& name, const std::string& owner)
    {
        const std::string old = owners[name];
        owners[name] = owner;
        signal("org.freedesktop.DBus", "/org/freedesktop/DBus",
               "org.freedesktop.DBus", "NameOwnerChanged",
               {Value::string(name), Value::string(old), Value::string(owner)});
    }

    //! Somebody calls an object of the connection; the reply, if any
    std::optional<Message> call(const std::string& sender,
                                const std::string& path,
                                const std::string& interface,
                                const std::string& member,
                                std::vector<Value> args = {})
    {
        Message message = Message::call(own_name, path, interface, member,
                                        std::move(args));
        message.sender = sender;
        message.serial = ++incoming;
        const size_t before = sent.size();
        deliver(message);
        for (size_t i = before; i < sent.size(); ++i) {
            if ((sent[i].type == Message::Type::Return ||
                 sent[i].type == Message::Type::Error) &&
                sent[i].reply_serial == message.serial) {
                return sent[i];
            }
        }
        return std::nullopt;
    }

    void deliver(const Message& message)
    {
        if (link != nullptr && link->on_message) {
            link->on_message(message);
        }
    }

    //! The connection is lost
    void close()
    {
        closed = true;
        if (link != nullptr && link->on_closed) {
            link->on_closed();
        }
    }

    //! The messages of `member` that were sent
    std::vector<Message> sent_of(const std::string& member) const
    {
        std::vector<Message> rv;
        std::copy_if(sent.begin(), sent.end(), std::back_inserter(rv),
                     [&member](const Message& message) {
                         return message.member == member;
                     });
        return rv;
    }

    std::vector<Message> sent;
    std::map<std::string, std::string> owners;
    std::set<std::string> taken; //!< names that `RequestName` does not give
    bool refuse = false;         //!< nothing can be sent

  private:
    class Link : public tiny::dbus::Transport {
      public:
        explicit Link(FakeDaemon* daemon_arg): daemon(daemon_arg) {}
        ~Link() override
        {
            if (daemon != nullptr) {
                daemon->link = nullptr;
            }
        }

        uint32_t send(const Message& message) override
        {
            if (daemon == nullptr || daemon->refuse || daemon->closed) {
                return 0;
            }
            Message copy = message;
            copy.serial = ++daemon->serial;
            daemon->sent.push_back(copy);
            return daemon->serial;
        }

        FakeDaemon* daemon;
    };

    void serve(const Message& message)
    {
        if (message.type != Message::Type::Call) {
            return;
        }
        std::optional<Message> reply;
        const auto method = methods.find(message.member);
        if (method != methods.end()) {
            reply = method->second(message);
        } else if (message.member == "Hello") {
            reply = Message::reply_to(message, {Value::string(own_name)});
        } else if (message.member == "GetNameOwner") {
            const std::string name = message.arg(0).as_string();
            const std::string owner = !name.empty() && name.front() == ':' &&
                                                      owners.count(name) == 0
                                              ? name
                                              : owners[name];
            reply = owner.empty()
                            ? Message::error_to(message,
                                                "org.freedesktop.DBus.Error."
                                                "NameHasNoOwner",
                                                "no owner")
                            : Message::reply_to(message,
                                                {Value::string(owner)});
        } else if (message.member == "RequestName") {
            const bool free = taken.count(message.arg(0).as_string()) == 0;
            reply = Message::reply_to(message, {Value::uint32(free ? 1 : 3)});
        }
        if (reply && !message.no_reply) {
            deliver(*reply);
        }
    }

    Link* link = nullptr;
    tiny::Timers* timers = nullptr;
    std::map<std::string, Answer> methods;
    size_t served = 0;
    uint32_t serial = 0;
    uint32_t incoming = 1000;
    bool closed = false;
};
