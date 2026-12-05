#include "demo/dbus_menu.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "demo/dbus_object.h"

namespace tiny::demo {

namespace {

using tiny::dbus::Message;
using tiny::dbus::Value;

constexpr int root = 0;

constexpr const char* introspection =
        "<node><interface name=\"com.canonical.dbusmenu\">"
        "<property name=\"Version\" type=\"u\" access=\"read\"/>"
        "<property name=\"TextDirection\" type=\"s\" access=\"read\"/>"
        "<property name=\"Status\" type=\"s\" access=\"read\"/>"
        "<property name=\"IconThemePath\" type=\"as\" access=\"read\"/>"
        "<method name=\"GetLayout\">"
        "<arg type=\"i\" direction=\"in\"/><arg type=\"i\" direction=\"in\"/>"
        "<arg type=\"as\" direction=\"in\"/>"
        "<arg type=\"u\" direction=\"out\"/>"
        "<arg type=\"(ia{sv}av)\" direction=\"out\"/></method>"
        "<method name=\"GetGroupProperties\">"
        "<arg type=\"ai\" direction=\"in\"/><arg type=\"as\" direction=\"in\"/>"
        "<arg type=\"a(ia{sv})\" direction=\"out\"/></method>"
        "<method name=\"GetProperty\">"
        "<arg type=\"i\" direction=\"in\"/><arg type=\"s\" direction=\"in\"/>"
        "<arg type=\"v\" direction=\"out\"/></method>"
        "<method name=\"Event\">"
        "<arg type=\"i\" direction=\"in\"/><arg type=\"s\" direction=\"in\"/>"
        "<arg type=\"v\" direction=\"in\"/><arg type=\"u\" direction=\"in\"/>"
        "</method>"
        "<method name=\"EventGroup\">"
        "<arg type=\"a(isvu)\" direction=\"in\"/>"
        "<arg type=\"ai\" direction=\"out\"/></method>"
        "<method name=\"AboutToShow\">"
        "<arg type=\"i\" direction=\"in\"/><arg type=\"b\" direction=\"out\"/>"
        "</method>"
        "<method name=\"AboutToShowGroup\">"
        "<arg type=\"ai\" direction=\"in\"/><arg type=\"ai\" "
        "direction=\"out\"/>"
        "<arg type=\"ai\" direction=\"out\"/></method>"
        "<signal name=\"LayoutUpdated\">"
        "<arg type=\"u\"/><arg type=\"i\"/></signal>"
        "<signal name=\"ItemsPropertiesUpdated\">"
        "<arg type=\"a(ia{sv})\"/><arg type=\"a(ias)\"/></signal>"
        "</interface></node>";

using Properties = std::vector<std::pair<std::string, Value>>;

bool known(int id)
{
    return id == root || TrayMenu::is_entry(id);
}

//! The properties of an entry, those of `wanted` only unless it is empty
Properties properties_of(const TrayMenu& menu, int id, const Value& wanted)
{
    Properties all;
    if (id == root) {
        all.emplace_back("children-display", Value::string("submenu"));
    } else if (id == TrayMenu::separator) {
        all.emplace_back("type", Value::string("separator"));
    } else {
        all.emplace_back("label", Value::string(TrayMenu::label(id)));
    }
    if (id == TrayMenu::checked) {
        all.emplace_back("toggle-type", Value::string("checkmark"));
        all.emplace_back("toggle-state", Value::int32(menu.is_checked ? 1 : 0));
    }
    const std::vector<Value>& names = wanted.items();
    if (names.empty()) {
        return all;
    }
    Properties rv;
    std::copy_if(
            all.begin(), all.end(), std::back_inserter(rv),
            [&names](const auto& one) {
                return std::any_of(
                        names.begin(), names.end(), [&one](const Value& name) {
                            return name.unwrapped().as_string() == one.first;
                        });
            });
    return rv;
}

//! `(ia{sv}av)`: the entry with what is below it
Value entry(const TrayMenu& menu, int id, const Value& wanted,
            std::vector<Value> children)
{
    return Value::structure({Value::int32(id),
                             Value::dictionary(properties_of(menu, id, wanted)),
                             Value::array("v", std::move(children))});
}

//! The entry, with the entries below it when `deep` (only the root has some)
Value node(const TrayMenu& menu, int id, bool deep, const Value& wanted)
{
    std::vector<Value> children;
    if (id == root && deep) {
        for (int one = TrayMenu::say_hello; one <= TrayMenu::remove; ++one) {
            children.push_back(Value::variant(entry(menu, one, wanted, {})));
        }
    }
    return entry(menu, id, wanted, std::move(children));
}

std::vector<int> ids_of(const Value& array)
{
    std::vector<int> rv;
    for (const Value& one : array.items()) {
        rv.push_back(static_cast<int>(one.unwrapped().as_int()));
    }
    return rv;
}

Value integers(const std::vector<int>& values)
{
    std::vector<Value> rv;
    rv.reserve(values.size());
    for (const int one : values) {
        rv.push_back(Value::int32(one));
    }
    return Value::array("i", std::move(rv));
}

Message wrong(const Message& call)
{
    return Message::error_to(call, tiny::dbus::error::invalid_args,
                             "no such entry of the menu");
}

} // namespace

Message DbusMenu::layout(const Message& call) const
{
    const auto parent = static_cast<int>(call.arg(0).as_int(-1));
    if (!known(parent)) {
        return wrong(call);
    }
    const bool deep = call.arg(1).as_int(-1) != 0;
    return Message::reply_to(call, {Value::uint32(revision),
                                    node(menu, parent, deep, call.arg(2))});
}

void DbusMenu::event(int id, const std::string& kind)
{
    if (kind == "clicked" && TrayMenu::is_entry(id) &&
        id != TrayMenu::separator) {
        clicked(id);
    }
}

Message DbusMenu::answer(const Message& call)
{
    const Properties own = {
            {"Version", Value::uint32(3)},
            {"TextDirection", Value::string("ltr")},
            {"Status", Value::string("normal")},
            {"IconThemePath", Value::strings({})},
    };
    if (auto reply = answer_object(call, interface, introspection, own)) {
        return *reply;
    }
    if (call.member == "GetLayout") {
        return layout(call);
    }
    if (call.member == "GetGroupProperties") {
        std::vector<int> ids = ids_of(call.arg(0));
        if (ids.empty()) {
            ids = {root, TrayMenu::say_hello, TrayMenu::separator,
                   TrayMenu::checked, TrayMenu::remove};
        }
        std::vector<Value> rv;
        for (const int id : ids) {
            if (known(id)) {
                rv.push_back(Value::structure(
                        {Value::int32(id), Value::dictionary(properties_of(
                                                   menu, id, call.arg(1)))}));
            }
        }
        return Message::reply_to(call,
                                 {Value::array("(ia{sv})", std::move(rv))});
    }
    if (call.member == "GetProperty") {
        const auto id = static_cast<int>(call.arg(0).as_int(-1));
        if (known(id)) {
            for (const auto& one : properties_of(menu, id, Value())) {
                if (one.first == call.arg(1).as_string()) {
                    return Message::reply_to(call,
                                             {Value::variant(one.second)});
                }
            }
        }
        return wrong(call);
    }
    if (call.member == "Event") {
        const auto id = static_cast<int>(call.arg(0).as_int(-1));
        if (!known(id)) {
            return wrong(call);
        }
        event(id, call.arg(1).as_string());
        return Message::reply_to(call);
    }
    if (call.member == "EventGroup") {
        std::vector<int> errors;
        for (const Value& one : call.arg(0).items()) {
            const auto id = static_cast<int>(one.unwrapped().at(0).as_int(-1));
            if (known(id)) {
                event(id, one.unwrapped().at(1).as_string());
            } else {
                errors.push_back(id);
            }
        }
        return Message::reply_to(call, {integers(errors)});
    }
    // nothing is made when it is about to be shown: no update is needed
    if (call.member == "AboutToShow") {
        return Message::reply_to(call, {Value::boolean(false)});
    }
    if (call.member == "AboutToShowGroup") {
        std::vector<int> errors;
        for (const int id : ids_of(call.arg(0))) {
            if (!known(id)) {
                errors.push_back(id);
            }
        }
        return Message::reply_to(call, {integers({}), integers(errors)});
    }
    return Message::error_to(call, tiny::dbus::error::unknown_method,
                             "no method " + call.member);
}

std::vector<Message> DbusMenu::changed(const std::string& path)
{
    ++revision;
    const std::vector<Value> updated = {
            Value::structure({Value::int32(TrayMenu::checked),
                              Value::dictionary(properties_of(
                                      menu, TrayMenu::checked, Value()))})};
    return {Message::signal(path, interface, "ItemsPropertiesUpdated",
                            {Value::array("(ia{sv})", updated),
                             Value::array("(ias)", {})}),
            Message::signal(path, interface, "LayoutUpdated",
                            {Value::uint32(revision), Value::int32(root)})};
}

} // namespace tiny::demo
