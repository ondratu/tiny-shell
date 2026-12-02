#ifdef TINY_HAVE_DBUS

#include "dbus/connect.h"

#include <dbus/dbus.h>
#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <utility>

namespace tiny::dbus {

namespace {

//! The values of one received message that are read; a bigger one is refused,
//! so a program can't make the shell eat the memory with one message
constexpr int max_values = 100000;
//! The messages that are handled in one round of the loop
constexpr int messages_per_round = 64;
//! The limits of the specification
constexpr size_t max_signature = 255;
constexpr int max_depth = 32;

bool valid_text(const std::string& text)
{
    return text.find('\0') == std::string::npos &&
           dbus_validate_utf8(text.c_str(), nullptr) != FALSE;
}

// the containers of D-Bus hold values, so the functions that walk them call
// themselves; the depth is checked in sendable(), libdbus checks what comes
// NOLINTBEGIN(misc-no-recursion)

//! libdbus ends the program on a value that is wrong, so each is checked
//! before it is put into a message
bool sendable(const Value& value, int depth)
{
    if (depth > max_depth || value.signature().size() > max_signature) {
        return false;
    }
    switch (value.type()) {
        case 0:
        case '{': // only in an array
            return false;
        case 's':
            return valid_text(value.as_string());
        case 'o':
            return valid_object_path(value.as_string());
        case 'g':
            return dbus_signature_validate(value.as_string().c_str(),
                                           nullptr) != FALSE;
        case 'h':
            // cppcheck-suppress pointerPositive ; get() of a Descriptor is an int
            return value.as_descriptor() && value.as_descriptor()->get() >= 0;
        case 'a': {
            if (dbus_signature_validate_single(value.signature().c_str(),
                                               nullptr) == FALSE) {
                return false;
            }
            return std::all_of(value.items().begin(), value.items().end(),
                               [&value, depth](const Value& item) {
                                   if (item.signature() != value.element()) {
                                       return false;
                                   }
                                   if (item.type() != '{') {
                                       return sendable(item, depth + 1);
                                   }
                                   return item.items().size() == 2 &&
                                          sendable(item.items()[0],
                                                   depth + 1) &&
                                          sendable(item.items()[1], depth + 1);
                               });
        }
        case '(':
        case 'v':
            if (value.items().empty()) {
                return false;
            }
            return std::all_of(value.items().begin(), value.items().end(),
                               [depth](const Value& item) {
                                   return sendable(item, depth + 1);
                               });
        default:
            return true; // the numbers
    }
}

template <typename T>
bool append_basic(DBusMessageIter* iter, char type, T value)
{
    return dbus_message_iter_append_basic(
                   iter, type, static_cast<const void*>(&value)) != FALSE;
}

bool append(DBusMessageIter* iter, const Value& value);

//! The container with the items, and with the data of an `ay`
bool append_container(DBusMessageIter* iter, int type, const char* contained,
                      const Value& value)
{
    DBusMessageIter inner;
    if (dbus_message_iter_open_container(iter, type, contained, &inner) ==
        FALSE) {
        return false;
    }
    bool ok = true;
    if (!value.as_bytes().empty()) {
        const char* data = value.as_bytes().data();
        ok = dbus_message_iter_append_fixed_array(
                     &inner, DBUS_TYPE_BYTE, static_cast<const void*>(&data),
                     static_cast<int>(value.as_bytes().size())) != FALSE;
    }
    for (const Value& item : value.items()) {
        ok = ok && append(&inner, item);
    }
    if (!ok) {
        dbus_message_iter_abandon_container(iter, &inner);
        return false;
    }
    return dbus_message_iter_close_container(iter, &inner) != FALSE;
}

bool append(DBusMessageIter* iter, const Value& value)
{
    const char type = value.type();
    switch (type) {
        case 'y':
            return append_basic(iter, type,
                                static_cast<unsigned char>(value.as_uint()));
        case 'b':
            return append_basic(iter, type,
                                static_cast<dbus_bool_t>(value.as_bool()));
        case 'n':
            return append_basic(iter, type,
                                static_cast<dbus_int16_t>(value.as_int()));
        case 'q':
            return append_basic(iter, type,
                                static_cast<dbus_uint16_t>(value.as_uint()));
        case 'i':
            return append_basic(iter, type,
                                static_cast<dbus_int32_t>(value.as_int()));
        case 'u':
            return append_basic(iter, type,
                                static_cast<dbus_uint32_t>(value.as_uint()));
        // the 64 bit types of libdbus are long or long long, by the system
        case 'x':
            return append_basic<dbus_int64_t>(iter, type, value.as_int());
        case 't':
            return append_basic<dbus_uint64_t>(iter, type, value.as_uint());
        case 'd':
            return append_basic(iter, type, value.as_real());
        case 's':
        case 'o':
        case 'g':
            return append_basic(iter, type, value.as_string().c_str());
        case 'h':
            return append_basic(iter, type, value.as_descriptor()->get());
        case 'a':
            return append_container(iter, DBUS_TYPE_ARRAY,
                                    value.element().c_str(), value);
        case '(':
            return append_container(iter, DBUS_TYPE_STRUCT, nullptr, value);
        case '{':
            return append_container(iter, DBUS_TYPE_DICT_ENTRY, nullptr, value);
        case 'v':
            return append_container(iter, DBUS_TYPE_VARIANT,
                                    value.items()[0].signature().c_str(),
                                    value);
        default:
            return false;
    }
}

template <typename T>
T basic_of(DBusMessageIter* iter)
{
    T value = {};
    dbus_message_iter_get_basic(iter, static_cast<void*>(&value));
    return value;
}

//! False when the message has more values than `budget`
bool decode(DBusMessageIter* iter, Value& out, int& budget)
{
    if (--budget < 0) {
        return false;
    }
    const int type = dbus_message_iter_get_arg_type(iter);
    switch (type) {
        case DBUS_TYPE_BYTE:
            out = Value::byte(basic_of<unsigned char>(iter));
            return true;
        case DBUS_TYPE_BOOLEAN:
            out = Value::boolean(basic_of<dbus_bool_t>(iter) != FALSE);
            return true;
        case DBUS_TYPE_INT16:
            out = Value::int16(basic_of<dbus_int16_t>(iter));
            return true;
        case DBUS_TYPE_UINT16:
            out = Value::uint16(basic_of<dbus_uint16_t>(iter));
            return true;
        case DBUS_TYPE_INT32:
            out = Value::int32(basic_of<dbus_int32_t>(iter));
            return true;
        case DBUS_TYPE_UINT32:
            out = Value::uint32(basic_of<dbus_uint32_t>(iter));
            return true;
        case DBUS_TYPE_INT64:
            out = Value::int64(basic_of<dbus_int64_t>(iter));
            return true;
        case DBUS_TYPE_UINT64:
            out = Value::uint64(basic_of<dbus_uint64_t>(iter));
            return true;
        case DBUS_TYPE_DOUBLE:
            out = Value::real(basic_of<double>(iter));
            return true;
        case DBUS_TYPE_STRING:
            out = Value::string(basic_of<const char*>(iter));
            return true;
        case DBUS_TYPE_OBJECT_PATH:
            out = Value::object_path(basic_of<const char*>(iter));
            return true;
        case DBUS_TYPE_SIGNATURE:
            out = Value::signature_of(basic_of<const char*>(iter));
            return true;
        case DBUS_TYPE_UNIX_FD: {
            const int fd = basic_of<int>(iter); // a copy that is ours
            out = Value::descriptor(std::make_shared<const Descriptor>(fd));
            return true;
        }
        default:
            break;
    }
    DBusMessageIter inner;
    dbus_message_iter_recurse(iter, &inner);
    std::string element;
    if (type == DBUS_TYPE_ARRAY) {
        char* signature = dbus_message_iter_get_signature(iter);
        if (signature == nullptr) {
            return false;
        }
        element = signature + 1; // without the 'a'
        dbus_free(signature);
        if (element == "y") {
            const char* data = nullptr;
            int count = 0;
            if (dbus_message_iter_get_arg_type(&inner) == DBUS_TYPE_BYTE) {
                dbus_message_iter_get_fixed_array(
                        &inner, static_cast<void*>(&data), &count);
            }
            out = Value::bytes(std::string(data == nullptr ? "" : data,
                                           static_cast<size_t>(count)));
            return true;
        }
    }
    std::vector<Value> items;
    for (; dbus_message_iter_get_arg_type(&inner) != DBUS_TYPE_INVALID;
         dbus_message_iter_next(&inner)) {
        items.emplace_back();
        if (!decode(&inner, items.back(), budget)) {
            return false;
        }
    }
    if (type == DBUS_TYPE_ARRAY) {
        out = Value::array(element, std::move(items));
    } else if (type == DBUS_TYPE_STRUCT) {
        out = Value::structure(std::move(items));
    } else if (type == DBUS_TYPE_DICT_ENTRY && items.size() == 2) {
        out = Value::entry(std::move(items[0]), std::move(items[1]));
    } else if (type == DBUS_TYPE_VARIANT && items.size() == 1) {
        out = Value::variant(std::move(items[0]));
    } else {
        return false;
    }
    return true;
}

// NOLINTEND(misc-no-recursion)

std::string text_or_empty(const char* text)
{
    return text == nullptr ? std::string() : std::string(text);
}

//! A message of libdbus; false in `complete` when its arguments are too big
Message message_of(DBusMessage* source, bool& complete)
{
    Message rv;
    switch (dbus_message_get_type(source)) {
        case DBUS_MESSAGE_TYPE_METHOD_CALL:
            rv.type = Message::Type::Call;
            break;
        case DBUS_MESSAGE_TYPE_METHOD_RETURN:
            rv.type = Message::Type::Return;
            break;
        case DBUS_MESSAGE_TYPE_ERROR:
            rv.type = Message::Type::Error;
            break;
        case DBUS_MESSAGE_TYPE_SIGNAL:
            rv.type = Message::Type::Signal;
            break;
        default:
            break;
    }
    rv.sender = text_or_empty(dbus_message_get_sender(source));
    rv.destination = text_or_empty(dbus_message_get_destination(source));
    rv.path = text_or_empty(dbus_message_get_path(source));
    rv.interface = text_or_empty(dbus_message_get_interface(source));
    rv.member = text_or_empty(dbus_message_get_member(source));
    rv.error_name = text_or_empty(dbus_message_get_error_name(source));
    rv.serial = dbus_message_get_serial(source);
    rv.reply_serial = dbus_message_get_reply_serial(source);
    rv.no_reply = dbus_message_get_no_reply(source) != FALSE;
    complete = true;
    int budget = max_values;
    DBusMessageIter iter;
    if (dbus_message_iter_init(source, &iter) == FALSE) {
        return rv; // no arguments
    }
    do {
        rv.args.emplace_back();
        if (!decode(&iter, rv.args.back(), budget)) {
            rv.args.clear();
            complete = false;
            break;
        }
    } while (dbus_message_iter_next(&iter) != FALSE);
    return rv;
}

bool valid_header(const Message& message)
{
    const auto optional_destination = [&message] {
        return message.destination.empty() ||
               valid_bus_name(message.destination);
    };
    // the interface of libdbus itself must not go over the wire
    if (message.interface == DBUS_INTERFACE_LOCAL ||
        message.path == DBUS_PATH_LOCAL) {
        return false;
    }
    switch (message.type) {
        case Message::Type::Call:
            return optional_destination() && valid_object_path(message.path) &&
                   (message.interface.empty() ||
                    valid_interface(message.interface)) &&
                   valid_member(message.member);
        case Message::Type::Signal:
            return optional_destination() && valid_object_path(message.path) &&
                   valid_interface(message.interface) &&
                   valid_member(message.member);
        case Message::Type::Return:
            return optional_destination() && message.reply_serial != 0;
        case Message::Type::Error:
            return optional_destination() && message.reply_serial != 0 &&
                   valid_interface(message.error_name);
        case Message::Type::Invalid:
            break;
    }
    return false;
}

//! The message of libdbus for `message`, null when it is not valid
DBusMessage* build(const Message& message)
{
    size_t signature = 0;
    for (const Value& value : message.args) {
        signature += value.signature().size();
        if (!sendable(value, 0)) {
            return nullptr;
        }
    }
    if (signature > max_signature || !valid_header(message)) {
        return nullptr;
    }
    int type = DBUS_MESSAGE_TYPE_METHOD_CALL;
    if (message.type == Message::Type::Signal) {
        type = DBUS_MESSAGE_TYPE_SIGNAL;
    } else if (message.type == Message::Type::Return) {
        type = DBUS_MESSAGE_TYPE_METHOD_RETURN;
    } else if (message.type == Message::Type::Error) {
        type = DBUS_MESSAGE_TYPE_ERROR;
    }
    DBusMessage* rv = dbus_message_new(type);
    if (rv == nullptr) {
        return nullptr;
    }
    bool ok = true;
    const auto set = [&ok, rv](dbus_bool_t (*setter)(DBusMessage*, const char*),
                               const std::string& text) {
        if (!text.empty()) {
            ok = ok && setter(rv, text.c_str()) != FALSE;
        }
    };
    set(&dbus_message_set_destination, message.destination);
    set(&dbus_message_set_path, message.path);
    set(&dbus_message_set_interface, message.interface);
    set(&dbus_message_set_member, message.member);
    set(&dbus_message_set_error_name, message.error_name);
    if (message.reply_serial != 0) {
        ok = ok &&
             dbus_message_set_reply_serial(rv, message.reply_serial) != FALSE;
    }
    if (message.type == Message::Type::Call) {
        dbus_message_set_no_reply(rv, message.no_reply ? TRUE : FALSE);
        dbus_message_set_auto_start(rv, message.no_auto_start ? FALSE : TRUE);
    }
    DBusMessageIter iter;
    dbus_message_iter_init_append(rv, &iter);
    for (const Value& value : message.args) {
        ok = ok && append(&iter, value);
    }
    if (!ok) {
        dbus_message_unref(rv);
        return nullptr;
    }
    return rv;
}

/**
 * @short A private connection of libdbus, its descriptors in the event loop.
 *
 * Nothing waits: libdbus tells which descriptors it wants (the watches), they
 * are read and written when `poll()` says so. The timeouts of libdbus are not
 * used, `Bus` has its own for the calls.
 */
class LibdbusTransport : public Transport {
  public:
    LibdbusTransport(DBusConnection* connection_arg, tiny::Timers& timers_arg,
                     tiny::FdWatch& watches_arg):
        connection(connection_arg), timers(timers_arg), watches(watches_arg)
    {}

    ~LibdbusTransport() override
    {
        dbus_connection_set_dispatch_status_function(connection, nullptr,
                                                     nullptr, nullptr);
        // calls the remove function for every watch
        dbus_connection_set_watch_functions(connection, nullptr, nullptr,
                                            nullptr, nullptr, nullptr);
        for (const auto& item : ids) {
            watches.remove(item.second);
        }
        if (filtered) {
            dbus_connection_remove_filter(connection, &filter, this);
        }
        timers.cancel(timer);
        dbus_connection_close(connection);
        dbus_connection_unref(connection);
    }

    //! Put the connection into the loop; false without memory
    bool start()
    {
        dbus_connection_set_exit_on_disconnect(connection, FALSE);
        filtered = dbus_connection_add_filter(connection, &filter, this,
                                              nullptr) != FALSE;
        if (!filtered) {
            return false;
        }
        dbus_connection_set_dispatch_status_function(connection, &status, this,
                                                     nullptr);
        return dbus_connection_set_watch_functions(connection, &add_watch,
                                                   &remove_watch, &toggle_watch,
                                                   this, nullptr) != FALSE;
    }

    uint32_t send(const Message& message) override
    {
        if (closed) {
            return 0;
        }
        DBusMessage* built = build(message);
        if (built == nullptr) {
            return 0;
        }
        dbus_uint32_t serial = 0;
        if (dbus_connection_send(connection, built, &serial) == FALSE) {
            serial = 0;
        }
        dbus_message_unref(built);
        return serial;
    }

  private:
    static dbus_bool_t add_watch(DBusWatch* watch, void* self)
    {
        static_cast<LibdbusTransport*>(self)->update(watch);
        return TRUE;
    }

    static void remove_watch(DBusWatch* watch, void* self)
    {
        static_cast<LibdbusTransport*>(self)->forget(watch);
    }

    static void toggle_watch(DBusWatch* watch, void* self)
    {
        static_cast<LibdbusTransport*>(self)->update(watch);
    }

    static void status(DBusConnection*, DBusDispatchStatus now, void* self)
    {
        if (now == DBUS_DISPATCH_DATA_REMAINS) {
            // dispatching from inside of libdbus is not allowed
            static_cast<LibdbusTransport*>(self)->dispatch_later();
        }
    }

    static DBusHandlerResult filter(DBusConnection*, DBusMessage* message,
                                    void* self)
    {
        static_cast<LibdbusTransport*>(self)->receive(message);
        return DBUS_HANDLER_RESULT_HANDLED;
    }

    void forget(DBusWatch* watch)
    {
        const auto it = ids.find(watch);
        if (it != ids.end()) {
            watches.remove(it->second);
            ids.erase(it);
        }
    }

    void update(DBusWatch* watch)
    {
        forget(watch);
        if (dbus_watch_get_enabled(watch) == FALSE) {
            return;
        }
        const unsigned flags = dbus_watch_get_flags(watch);
        const int read_events = (flags & DBUS_WATCH_READABLE) != 0 ? POLLIN : 0;
        const int write_events =
                (flags & DBUS_WATCH_WRITABLE) != 0 ? POLLOUT : 0;
        const auto events = static_cast<short>(read_events | write_events);
        ids[watch] = watches.add(
                dbus_watch_get_unix_fd(watch),
                [this, watch, flags] {
                    dbus_watch_handle(watch, flags); // it may remove the watch
                    dispatch();
                },
                events);
    }

    void dispatch_later()
    {
        if (timer == 0) {
            timer = timers.after(std::chrono::milliseconds(0), [this] {
                timer = 0;
                dispatch();
            });
        }
    }

    void dispatch()
    {
        for (int i = 0; dbus_connection_get_dispatch_status(connection) ==
                        DBUS_DISPATCH_DATA_REMAINS;
             ++i) {
            if (i == messages_per_round) {
                dispatch_later(); // the rest after the X events
                return;
            }
            dbus_connection_dispatch(connection);
        }
    }

    void receive(DBusMessage* source)
    {
        if (dbus_message_is_signal(source, DBUS_INTERFACE_LOCAL,
                                   "Disconnected") != FALSE) {
            if (!closed) {
                closed = true;
                if (on_closed) {
                    on_closed();
                }
            }
            return;
        }
        bool complete = false;
        Message message = message_of(source, complete);
        if (!complete) {
            if (message.type == Message::Type::Call) {
                send(Message::error_to(message, error::limits,
                                       "The message is too big"));
                return;
            }
            if (message.type == Message::Type::Signal) {
                return;
            }
            message.type = Message::Type::Error;
            message.error_name = error::limits;
        }
        if (on_message) {
            on_message(message);
        }
    }

    DBusConnection* connection;
    tiny::Timers& timers;
    tiny::FdWatch& watches;
    std::map<DBusWatch*, tiny::FdWatch::Id> ids;
    tiny::Timers::Id timer = 0;
    bool filtered = false;
    bool closed = false;
};

} // namespace

bool available()
{
    return true;
}

std::unique_ptr<Transport> open_transport(const std::string& address,
                                          tiny::Timers& timers,
                                          tiny::FdWatch& watches,
                                          std::string* error)
{
    DBusError problem;
    dbus_error_init(&problem);
    // not dbus_bus_get: it waits for the answer to Hello, `Bus` does not
    DBusConnection* connection =
            dbus_connection_open_private(address.c_str(), &problem);
    if (connection == nullptr) {
        if (error != nullptr) {
            *error = problem.message == nullptr ? "can't connect"
                                                : problem.message;
        }
        dbus_error_free(&problem);
        return nullptr;
    }
    dbus_error_free(&problem);
    auto rv = std::make_unique<LibdbusTransport>(connection, timers, watches);
    if (!rv->start()) {
        if (error != nullptr) {
            *error = "not enough memory";
        }
        return nullptr;
    }
    return rv;
}

} // namespace tiny::dbus

#endif // TINY_HAVE_DBUS
