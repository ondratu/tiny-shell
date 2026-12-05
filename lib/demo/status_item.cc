#include "demo/status_item.h"

#include <unistd.h>

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

#include "demo/dbus_object.h"

namespace tiny::demo {

namespace {

using tiny::dbus::Message;
using tiny::dbus::Value;

struct Names {
    const char* watcher;
    const char* item; //!< the interface, also the start of the name
};

constexpr std::array<Names, 2> names = {
        {{"org.kde.StatusNotifierWatcher", "org.kde.StatusNotifierItem"},
         {"org.freedesktop.StatusNotifierWatcher",
          "org.freedesktop.StatusNotifierItem"}}};

constexpr const char* watcher_object = "/StatusNotifierWatcher";
constexpr int picture_size = 22;

Message watcher_property(size_t which, const char* property)
{
    const char* watcher = names.at(which).watcher;
    return Message::call(watcher, watcher_object,
                         "org.freedesktop.DBus.Properties", "Get",
                         {Value::string(watcher), Value::string(property)});
}

bool nobody(const Message& reply)
{
    return reply.error_name == "org.freedesktop.DBus.Error.ServiceUnknown" ||
           reply.error_name == "org.freedesktop.DBus.Error.NameHasNoOwner";
}

//! `a(iiay)`: the picture, each pixel in network byte order
Value pixmaps()
{
    std::string bytes;
    for (const uint32_t pixel : tray_picture(picture_size)) {
        for (const int shift : {24, 16, 8, 0}) {
            bytes += static_cast<char>((pixel >> shift) & 0xFF);
        }
    }
    return Value::array("(iiay)",
                        {Value::structure({Value::int32(picture_size),
                                           Value::int32(picture_size),
                                           Value::bytes(std::move(bytes))})});
}

//! Whether the entry of the list of a watcher means the name
bool names_item(const std::string& entry, const std::string& name)
{
    if (name.empty() || entry.compare(0, name.size(), name) != 0) {
        return false;
    }
    return entry.size() == name.size() || entry[name.size()] == '/' ||
           entry[name.size()] == '@';
}

std::string introspection(const std::string& interface)
{
    std::string rv = "<node><interface name=\"" + interface + "\">";
    for (const char* property :
         {"Category s", "Id s", "Title s", "Status s", "WindowId i",
          "IconName s", "IconPixmap a(iiay)", "ToolTip (sa(iiay)ss)",
          "ItemIsMenu b", "Menu o"}) {
        const std::string text = property;
        const size_t space = text.find(' ');
        rv += R"(<property name=")" + text.substr(0, space) + R"(" type=")" +
              text.substr(space + 1) + R"(" access="read"/>)";
    }
    for (const char* method :
         {"ContextMenu", "Activate", "SecondaryActivate"}) {
        rv += std::string("<method name=\"") + method +
              "\"><arg name=\"x\" type=\"i\" direction=\"in\"/>"
              "<arg name=\"y\" type=\"i\" direction=\"in\"/></method>";
    }
    rv += "<method name=\"Scroll\">"
          "<arg name=\"delta\" type=\"i\" direction=\"in\"/>"
          "<arg name=\"orientation\" type=\"s\" direction=\"in\"/></method>"
          "</interface></node>";
    return rv;
}

} // namespace

StatusItem::StatusItem(SessionBus& bus_arg, SessionBus::Connect connect_arg,
                       tiny::Timers& timers_arg, Emit emit_arg):
    session(bus_arg),
    connect(std::move(connect_arg)),
    timers(timers_arg),
    emit(std::move(emit_arg)),
    dbus_menu(menu, [this](int id) {
        // later: the reply goes out first
        timers.after(std::chrono::milliseconds(0), [this, id] { chosen(id); });
    })
{}

StatusItem::~StatusItem()
{
    timers.cancel(cleanup);
}

Json StatusItem::about() const
{
    return Json::object().set("kind", "sni");
}

tiny::dbus::Bus* StatusItem::attach(const Done& done)
{
    std::string why;
    tiny::dbus::Bus* found = session.get(why);
    if (found == nullptr) {
        done(Result::unsupported(why));
        return nullptr;
    }
    if (busy) {
        done(Result::fail("the command before still waits"));
        return nullptr;
    }
    return found;
}

void StatusItem::add(const Done& done)
{
    tiny::dbus::Bus* bus = attach(done);
    if (bus == nullptr) {
        return;
    }
    if (shown) {
        done(Result::fail("the icon is there already", about()));
        return;
    }
    calls = std::make_unique<tiny::dbus::Scope>(*bus);
    owner.clear();
    lost.clear();
    busy = true;
    probe(0, done);
}

void StatusItem::give_up(const Done& done, const Result& result)
{
    withdraw();
    busy = false;
    done(result);
}

void StatusItem::probe(size_t which, const Done& done)
{
    const auto reply = [this, which, done](const Message& answer) {
        if (answer.type != Message::Type::Error) {
            watcher = which;
            claim(answer.arg(0).as_bool(), done);
        } else if (!nobody(answer)) {
            give_up(done, call_failed(answer, names.at(which).watcher));
        } else if (which + 1 < names.size()) {
            probe(which + 1, done);
        } else {
            give_up(done,
                    Result::unsupported("there is no StatusNotifierWatcher",
                                        about()));
        }
    };
    if (!calls->call(watcher_property(which, "IsStatusNotifierHostRegistered"),
                     reply)) {
        give_up(done, Result::fail("the call can't be sent", about()));
    }
}

void StatusItem::claim(bool host, const Done& done)
{
    std::string why;
    auto fresh = std::make_unique<Link>();
    fresh->bus = connect(why);
    if (!fresh->bus) {
        give_up(done, Result::unsupported("no session bus: " + why, about()));
        return;
    }
    fresh->calls = std::make_unique<tiny::dbus::Scope>(*fresh->bus);
    link = std::move(fresh);
    // never used before: a watcher may still list an item that went
    name = std::string(names.at(watcher).item) + "-" +
           std::to_string(getpid()) + "-" + std::to_string(++made);
    const Link* own = link.get();
    link->bus->on_closed = [this, own] {
        if (link.get() == own) {
            lose("the connection of the item is closed");
        }
    };
    // exported first: whoever sees the name may ask at once
    link->bus->export_object(
            object, [this](const Message& call) { return answer(call); });
    link->bus->export_object(menu_object, [this](const Message& call) {
        return dbus_menu.answer(call);
    });
    // nothing of the connection is called any more when it is closed
    const auto claimed = [this, host, done](const Message& reply) {
        if (tiny::dbus::name_granted(reply)) {
            enroll(host, done);
        } else {
            give_up(done, Result::fail("the bus does not give the name " + name,
                                       about()));
        }
    };
    if (!link->calls->call(tiny::dbus::request_name_call(name), claimed)) {
        give_up(done, Result::fail("the call can't be sent", about()));
    }
}

void StatusItem::enroll(bool host, const Done& done)
{
    const char* service = names.at(watcher).watcher;
    const auto listed = [this, host, done](const std::optional<Result>& wrong) {
        if (wrong) {
            give_up(done, *wrong);
            return;
        }
        if (!lost.empty()) {
            give_up(done,
                    Result::fail("the icon went while it was added: " + lost,
                                 about()));
            return;
        }
        busy = false;
        shown = true;
        const Json data = about().set("name", name)
                                  .set("watcher", names.at(watcher).watcher)
                                  .set("host", host);
        done(host ? Result::ok(data)
                  : Result::unsupported("no StatusNotifierHost shows the icons",
                                        data));
    };
    const auto reply = [this, done, listed, service](const Message& answer) {
        if (answer.type == Message::Type::Error) {
            give_up(done, call_failed(answer, service));
            return;
        }
        await_list(name, link->bus->unique_name(), true, attempts, listed);
    };
    // followed from before the item is registered: no change is missed
    calls->watch_name(service,
                      [this](const std::string& now) { on_owner(now); });
    // from the connection of the item: the watcher notes who asks
    if (!link->calls->call(Message::call(service, watcher_object, service,
                                         "RegisterStatusNotifierItem",
                                         {Value::string(name)}),
                           reply)) {
        give_up(done, Result::fail("the call can't be sent", about()));
    }
}

void StatusItem::await_list(const std::string& item, const std::string& unique,
                            bool wanted, int left, const Waited& then)
{
    const auto reply = [this, item, unique, wanted, left,
                        then](const Message& answer) {
        if (answer.type == Message::Type::Error) {
            then(call_failed(answer, names.at(watcher).watcher));
            return;
        }
        // a watcher tells an item by its name or by that of the connection,
        // with or without the path
        const std::vector<Value>& items = answer.arg(0).items();
        const bool found = std::any_of(
                items.begin(), items.end(), [&item, &unique](const Value& one) {
                    const std::string& text = one.unwrapped().as_string();
                    return names_item(text, item) || names_item(text, unique);
                });
        if (found == wanted) {
            then(std::nullopt);
        } else if (left > 1) {
            timers.after(pause, [this, item, unique, wanted, left, then] {
                await_list(item, unique, wanted, left - 1, then);
            });
        } else {
            then(Result::fail(wanted ? "the watcher does not list the item"
                                     : "the watcher still lists the item",
                              about()));
        }
    };
    if (!calls->call(watcher_property(watcher, "RegisteredStatusNotifierItems"),
                     reply)) {
        then(Result::fail("the call can't be sent", about()));
    }
}

void StatusItem::remove(const Done& done)
{
    tiny::dbus::Bus* bus = attach(done);
    if (bus == nullptr) {
        return;
    }
    if (!shown) {
        done(Result::fail("there is no icon", about()));
        return;
    }
    const std::string gone = name;
    const std::string unique = link->bus->unique_name();
    calls = std::make_unique<tiny::dbus::Scope>(*bus); // ends the watch
    withdraw();
    busy = true;
    await_list(gone, unique, false, attempts,
               [this, done](const std::optional<Result>& wrong) {
                   busy = false;
                   done(wrong ? *wrong : Result::ok(about()));
               });
}

void StatusItem::withdraw()
{
    shown = false;
    name.clear();
    if (link) {
        retired.push_back(std::move(link));
        timers.cancel(cleanup);
        cleanup = timers.after(std::chrono::milliseconds(0),
                               [this] { retired.clear(); });
    }
}

void StatusItem::lose(const std::string& by)
{
    if (!shown) {
        lost = by;
        return;
    }
    withdraw();
    emit("tray.removed", about().set("by", by));
}

void StatusItem::on_owner(const std::string& now)
{
    const bool gone = now.empty() || (!owner.empty() && now != owner);
    owner = now;
    if (gone) {
        lose("the watcher is gone");
    }
}

Message StatusItem::answer(const Message& call)
{
    const std::string interface = names.at(watcher).item;
    const std::vector<std::pair<std::string, Value>> properties = {
            {"Category", Value::string("ApplicationStatus")},
            {"Id", Value::string("tiny-demo")},
            {"Title", Value::string("Tiny Demo")},
            {"Status", Value::string("Active")},
            {"WindowId", Value::int32(0)},
            {"IconName", Value::string("")},
            {"IconPixmap", pixmaps()},
            {"ToolTip",
             Value::structure({Value::string(""), Value::array("(iiay)", {}),
                               Value::string("Tiny Demo"),
                               Value::string("A test icon")})},
            {"ItemIsMenu", Value::boolean(false)},
            {"Menu", Value::object_path(menu_object)},
    };
    if (auto reply = answer_object(call, interface, introspection(interface),
                                   properties)) {
        return *reply;
    }
    std::string how;
    if (call.member == "Activate") {
        how = "activate";
    } else if (call.member == "SecondaryActivate") {
        how = "secondary";
    } else if (call.member == "ContextMenu") {
        how = "context";
    }
    if (!how.empty()) {
        emit("tray.activated", about().set("how", how)
                                       .set("x", call.arg(0).as_int())
                                       .set("y", call.arg(1).as_int()));
    } else if (call.member == "Scroll") {
        emit("tray.activated",
             about().set("how", "scroll")
                     .set("delta", call.arg(0).as_int())
                     .set("orientation", call.arg(1).as_string()));
    } else if (call.member != "ProvideXdgActivationToken") {
        return Message::error_to(call, tiny::dbus::error::unknown_method,
                                 "no method " + call.member);
    }
    return Message::reply_to(call);
}

void StatusItem::chosen(int id)
{
    // a host may show the menu while the item still waits to be listed
    if (!link) {
        return;
    }
    Json data = about().set("item", TrayMenu::label(id));
    if (id == TrayMenu::checked) {
        menu.is_checked = !menu.is_checked;
        data.set("checked", menu.is_checked);
        for (const Message& signal : dbus_menu.changed(menu_object)) {
            link->bus->send(signal);
        }
    }
    emit("tray.menu", data);
    if (id == TrayMenu::remove) {
        lose("the menu");
    }
}

} // namespace tiny::demo
