#pragma once

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "dbus/message.h"
#include "dbus/transport.h"
#include "timers.h"

namespace tiny::dbus {

/**
 * @short A connection to a bus: calls with their replies, signals, the owners
 * of names and objects that others call.
 *
 * Nothing blocks: a call returns at once and its function gets the reply later
 * from the event loop. No function is ever called from inside of a function of
 * the bus. The functions may call the bus (also unsubscribe themselves), but
 * must not destroy it.
 *
 * The signals of a well known name (`org.freedesktop.login1`) are taken only
 * from the connection that owns the name: anybody on a bus may send a signal
 * to anybody, so the sender decides whether it is believed.
 */
class Bus {
  public:
    using Reply = std::function<void(const Message& reply)>;
    using Handler = std::function<void(const Message& signal)>;
    //! The answer to a call of an exported object. A message of the type
    //! `Invalid` (a default one) means that the answer comes later: the owner
    //! keeps a copy of the call and sends `Message::reply_to()` or
    //! `error_to()` of it with `send()` (an agent that asks the user first).
    using Method = std::function<Message(const Message& call)>;
    using Owner = std::function<void(const std::string& owner)>;
    using Id = unsigned long;

    static constexpr std::chrono::seconds default_timeout{25};

    //! `timers` must live longer than the bus. Says `Hello` to the bus.
    Bus(std::unique_ptr<Transport> transport, tiny::Timers& timers);

    //! Cancels everything, no function is called
    ~Bus();

    Bus(const Bus&) = delete;
    Bus& operator=(const Bus&) = delete;

    bool connected() const { return open; }

    //! The name that the bus gave us, "" until it answered
    const std::string& unique_name() const { return name; }

    /**
     * @short Call a method; `reply` gets a `Return` or an `Error` later.
     *
     * An error comes also when nothing answers in `timeout`
     * (`error::no_reply`) and when the connection is lost
     * (`error::disconnected`). Without `reply` no answer is asked for. Returns
     * the id for `cancel()`, 0 when the message can't be sent (`reply` is not
     * called then).
     */
    Id call(Message message, Reply reply = nullptr,
            std::chrono::milliseconds timeout = default_timeout);

    //! Forget a call: its function is not called any more
    void cancel(Id id);

    //! Send a signal (or any message that needs no answer)
    bool send(const Message& message);

    //! Call `handler` for the signals of `match`; the id for `unsubscribe()`
    Id subscribe(const Match& match, Handler handler);
    void unsubscribe(Id id);

    /**
     * @short Follow who owns a name.
     *
     * `changed` gets the unique name of the owner, "" for none: once when the
     * bus has told it, and at every change. All get "" when the connection is
     * lost.
     */
    Id watch_name(const std::string& watched, Owner changed);
    void unwatch_name(Id id);

    //! Ask to own a name; `done` gets whether it is ours now (the request does
    //! not wait in a queue). Like `call()`: 0 when it can't be sent.
    Id request_name(const std::string& wanted,
                    const std::function<void(bool owned)>& done);
    void release_name(const std::string& owned);

    //! Answer the calls to the object at `path`
    void export_object(const std::string& path, Method method);
    void remove_object(const std::string& path);
    //! Whether an object is exported at `path` (by anybody who uses the bus)
    bool has_object(const std::string& path) const
    {
        return objects.count(path) != 0;
    }

    //! The connection is lost; called after the replies and the owners were
    //! told
    std::function<void()> on_closed;

  private:
    struct Pending {
        Reply reply;
        tiny::Timers::Id timer = 0;
    };

    struct Subscription {
        Match match;
        Handler handler;
        bool follows_owner = false; //!< `owner_watch` is of its sender
        Id owner_watch = 0;
    };

    struct Name {
        std::string owner;
        bool known = false;
        Id signal = 0; //!< the subscription of `NameOwnerChanged`
        Id query = 0;  //!< `GetNameOwner` that waits
        std::set<Id> watchers;
    };

    struct Watcher {
        std::string name;
        Owner changed;
    };

    Message bus_call(const char* member, std::vector<Value> args) const;
    void on_message(const Message& message);
    void on_reply(const Message& message);
    void on_signal(const Message& message);
    void on_call(const Message& message);
    void on_closed_transport();
    bool accepts(const Subscription& subscription, const Message& signal) const;
    void set_owner(const std::string& watched, const std::string& owner);
    //! Tell one watcher the owner, from the loop
    void tell_later(Id id);

    std::unique_ptr<Transport> transport;
    tiny::Timers& timers;
    bool open = true;
    std::string name;
    Id next_id = 1;
    std::map<uint32_t, Id> serials; //!< of the calls that wait
    std::map<Id, Pending> pending;
    std::map<Id, Subscription> subscriptions;
    std::map<std::string, Name> names;
    std::map<Id, Watcher> watchers;
    std::map<std::string, Method> objects;
    std::set<tiny::Timers::Id> later; //!< the timers of `tell_later()`
};

/**
 * @short The calls, subscriptions and watches of one owner, cancelled with it.
 *
 * A plain member, like `EventConnections` of the toolkit: an object that is
 * destroyed must not get a reply any more.
 */
class Scope {
  public:
    explicit Scope(Bus& bus_arg): bus(bus_arg) {}
    ~Scope() { clear(); }

    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

    //! See `Bus::call`; false when the message can't be sent
    bool call(Message message, Bus::Reply reply,
              std::chrono::milliseconds timeout = Bus::default_timeout);
    void subscribe(const Match& match, Bus::Handler handler);
    void watch_name(const std::string& name, Bus::Owner changed);

    //! Cancel all of them
    void clear();

    Bus& get_bus() const { return bus; }

  private:
    Bus& bus;
    std::set<Bus::Id> calls;
    std::vector<Bus::Id> signals;
    std::vector<Bus::Id> watches;
};

} // namespace tiny::dbus
