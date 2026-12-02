#pragma once

// A program with a status icon and a menu on the bus of fake_bus.h

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "dbus/value.h"
#include "fake_bus.h"

namespace fake_item {

using tiny::dbus::Message;
using tiny::dbus::Value;

constexpr const char* watcher_path = "/StatusNotifierWatcher";
constexpr const char* watcher = "org.kde.StatusNotifierWatcher";
constexpr const char* item = "org.kde.StatusNotifierItem";
constexpr const char* menu = "com.canonical.dbusmenu";

//! A picture of `IconPixmap`: `width` x `height` pixels of one color
//! 0xAARRGGBB
inline Value pixmap(int width, int height, uint32_t argb)
{
    std::string data;
    for (int i = 0; i < width * height; ++i) {
        for (const int shift : {24, 16, 8, 0}) {
            data.push_back(static_cast<char>((argb >> shift) & 0xff));
        }
    }
    return Value::structure(
            {Value::int32(width), Value::int32(height), Value::bytes(data)});
}

inline Value pixmaps(std::vector<Value> list)
{
    return Value::array("(iiay)", std::move(list));
}

//! An entry of a menu, `(ia{sv}av)`
inline Value entry(int id,
                   std::vector<std::pair<std::string, Value>> properties,
                   const std::vector<Value>& children = {})
{
    std::vector<Value> wrapped;
    wrapped.reserve(children.size());
    for (const Value& child : children) {
        wrapped.push_back(Value::variant(child));
    }
    return Value::structure({Value::int32(id),
                             Value::dictionary(std::move(properties)),
                             Value::array("v", std::move(wrapped))});
}

inline Value labelled(int id, const std::string& label)
{
    return entry(id, {{"label", Value::string(label)}});
}

//! The program: what `GetAll` and `GetLayout` of it answer
struct Program {
    explicit Program(FakeDaemon& daemon_arg): daemon(daemon_arg)
    {
        daemon.on("GetAll", [this](const Message& call) {
            return Message::reply_to(call, {Value::dictionary(properties)});
        });
        daemon.on("GetLayout", [this](const Message& call) {
            return Message::reply_to(call,
                                     {Value::uint32(1), entry(0, {}, rows)});
        });
        daemon.answer("AboutToShow", {Value::boolean(false)});
    }

    //! `RegisterStatusNotifierItem` of the program `sender`
    std::optional<Message> add(const std::string& argument,
                               const std::string& sender = ":1.20")
    {
        auto reply = daemon.call(sender, watcher_path, watcher,
                                 "RegisterStatusNotifierItem",
                                 {Value::string(argument)});
        daemon.pump();
        return reply;
    }

    //! A signal of the item at `/StatusNotifierItem`
    void signal(const std::string& member, std::vector<Value> args = {},
                const std::string& sender = ":1.20")
    {
        daemon.signal(sender, "/StatusNotifierItem", item, member,
                      std::move(args));
        daemon.pump();
    }

    FakeDaemon& daemon;
    std::vector<std::pair<std::string, Value>> properties;
    std::vector<Value> rows; //!< of the menu
};

//! The key of the item that `add(":1.20")` makes
constexpr const char* key = ":1.20/StatusNotifierItem";

} // namespace fake_item
