#include "wm/dbus_menu.h"

#include <utility>

namespace tiny::wm {

namespace {

using tiny::dbus::Message;
using tiny::dbus::Value;

constexpr const char* menu_interface = "com.canonical.dbusmenu";

//! The longest label that is kept, in bytes
constexpr size_t max_label = 200;

//! Cut to `max_label` bytes, at a start of a character of UTF-8
std::string shortened(std::string text)
{
    if (text.size() <= max_label) {
        return text;
    }
    size_t end = max_label;
    while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
        --end;
    }
    text.resize(end);
    return text + "…";
}

// a menu holds menus, the depth is limited
// NOLINTNEXTLINE(misc-no-recursion)
bool read_entry(const Value& layout, MenuEntry& entry, int depth, size_t& left)
{
    const Value& value = layout.unwrapped();
    if (value.type() != '(' || value.items().size() != 3 || left == 0) {
        return false;
    }
    --left;
    entry.id = static_cast<int>(value.at(0).as_int());
    const Value& properties = value.at(1);
    entry.label = shortened(menu_label(properties.lookup("label").as_string()));
    entry.separator = properties.lookup("type").as_string() == "separator";
    entry.enabled = properties.lookup("enabled").as_bool(true);
    entry.visible = properties.lookup("visible").as_bool(true);
    entry.toggle = properties.lookup("toggle-type").as_string();
    entry.checked = properties.lookup("toggle-state").as_int() == 1;
    entry.submenu =
            properties.lookup("children-display").as_string() == "submenu";
    if (depth >= max_menu_depth) {
        return true;
    }
    for (const Value& child : value.at(2).items()) {
        MenuEntry read;
        if (read_entry(child, read, depth + 1, left)) {
            entry.children.push_back(std::move(read));
        }
    }
    entry.submenu = entry.submenu || !entry.children.empty();
    return true;
}

std::string row_text(const MenuEntry& entry, bool open)
{
    std::string rv;
    if (entry.toggle == "checkmark") {
        rv = entry.checked ? "✓ " : "   ";
    } else if (entry.toggle == "radio") {
        rv = entry.checked ? "● " : "○ ";
    }
    rv += entry.label;
    if (entry.submenu) {
        rv += open ? "  ▾" : "  ▸";
    }
    return rv;
}

// NOLINTNEXTLINE(misc-no-recursion)
void add_rows(const MenuEntry& menu, const std::set<int>& open, int depth,
              std::vector<MenuRow>& rows)
{
    const size_t start = rows.size();
    bool separator = false; //!< one waits for an entry after it
    for (const MenuEntry& entry : menu.children) {
        if (!entry.visible) {
            continue;
        }
        if (entry.separator) {
            separator = rows.size() > start;
            continue;
        }
        if (separator) {
            rows.push_back({0, "", depth, true, false, false});
            separator = false;
        }
        const bool opened = entry.submenu && open.count(entry.id) > 0;
        rows.push_back({entry.id, row_text(entry, opened), depth, false,
                        entry.enabled, entry.submenu});
        if (opened && entry.enabled) {
            add_rows(entry, open, depth + 1, rows);
        }
    }
}

} // namespace

std::string menu_label(const std::string& text)
{
    std::string rv;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '_') {
            if (i + 1 < text.size() && text[i + 1] == '_') {
                rv += '_';
                ++i;
            }
        } else {
            rv += text[i] == '\n' ? ' ' : text[i];
        }
    }
    return rv;
}

std::optional<MenuEntry> read_menu(const Value& layout)
{
    MenuEntry rv;
    size_t left = max_menu_entries + 1; // the root is not a row
    if (!read_entry(layout, rv, 0, left)) {
        return std::nullopt;
    }
    return rv;
}

std::vector<MenuRow> menu_rows(const MenuEntry& root, const std::set<int>& open)
{
    std::vector<MenuRow> rv;
    add_rows(root, open, 0, rv);
    return rv;
}

DbusMenu::DbusMenu(tiny::dbus::Bus& bus_arg, std::string service_arg,
                   std::string path_arg):
    bus(bus_arg),
    service(std::move(service_arg)),
    path(std::move(path_arg)),
    scope(bus_arg)
{
    const auto changed = [this](const Message&) { fetch(); };
    scope.subscribe({service, path, menu_interface, "LayoutUpdated", ""},
                    changed);
    scope.subscribe(
            {service, path, menu_interface, "ItemsPropertiesUpdated", ""},
            changed);
}

DbusMenu::~DbusMenu()
{
    if (is_loaded) {
        event(0, "closed", 0);
    }
}

Message DbusMenu::request(const char* member, std::vector<Value> args) const
{
    Message rv = Message::call(service, path, menu_interface, member,
                               std::move(args));
    rv.no_auto_start = true;
    return rv;
}

void DbusMenu::load()
{
    about_to_show(0, true);
}

void DbusMenu::open_submenu(int id)
{
    about_to_show(id, false);
}

void DbusMenu::about_to_show(int id, bool must_fetch)
{
    const auto shown = [this, must_fetch](const Message& reply) {
        // not every program has it; true: it has changed the menu
        if (must_fetch || reply.arg(0).as_bool()) {
            fetch();
        }
    };
    if (!scope.call(request("AboutToShow", {Value::int32(id)}), shown)) {
        fail();
    }
}

void DbusMenu::fetch()
{
    if (fetching) {
        again = true;
        return;
    }
    fetching =
            scope.call(request("GetLayout", {Value::int32(0), Value::int32(-1),
                                             Value::strings({})}),
                       [this](const Message& reply) { on_layout(reply); });
}

void DbusMenu::on_layout(const Message& reply)
{
    fetching = false;
    auto read = reply.type == Message::Type::Return ? read_menu(reply.arg(1))
                                                    : std::nullopt;
    if (again) {
        again = false;
        fetch();
    }
    if (!read) {
        if (!is_loaded) {
            fail(); // it may destroy the menu
        }
        return;
    }
    menu = std::move(*read);
    if (!is_loaded) {
        is_loaded = true;
        event(0, "opened", 0);
    }
    // a copy: the function may destroy the menu
    if (const auto changed = on_changed) {
        changed();
    }
}

void DbusMenu::fail() const
{
    // a copy: the function may destroy the menu
    if (const auto failed = on_failed) {
        failed();
    }
}

void DbusMenu::event(int id, const char* what, uint32_t timestamp)
{
    Message message = request("Event", {Value::int32(id), Value::string(what),
                                        Value::variant(Value::int32(0)),
                                        Value::uint32(timestamp)});
    bus.call(std::move(message));
}

void DbusMenu::click(int id, uint32_t timestamp)
{
    event(id, "clicked", timestamp);
}

} // namespace tiny::wm
