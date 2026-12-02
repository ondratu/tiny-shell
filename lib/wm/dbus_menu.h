#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "dbus/bus.h"

namespace tiny::wm {

//! An entry of a menu of `com.canonical.dbusmenu`, with its submenu (an entry
//! holds entries; the depth is limited, see `max_menu_depth`)
// NOLINTNEXTLINE(misc-no-recursion)
struct MenuEntry {
    int id = 0;
    std::string label;  //!< without the marks of the mnemonics
    std::string toggle; //!< "", "checkmark" or "radio"
    bool checked = false;
    bool separator = false;
    bool enabled = true;
    bool visible = true;
    bool submenu = false;
    std::vector<MenuEntry> children;
};

//! The limits of a menu that is read: the entries in all, and how deep
constexpr size_t max_menu_entries = 500;
constexpr int max_menu_depth = 8;

//! The label without the mnemonic marks: `_` is dropped, `__` is one `_`
std::string menu_label(const std::string& text);

//! The layout `(ia{sv}av)` of `GetLayout`; nothing when it is not one. What
//! is beyond the limits is left out.
std::optional<MenuEntry> read_menu(const tiny::dbus::Value& layout);

//! A row of a menu as it is shown
struct MenuRow {
    int id = 0;
    std::string text; //!< with the marks of the toggles and of the submenus
    int depth = 0;    //!< of the submenus that it is in
    bool separator = false;
    bool enabled = true;
    bool submenu = false; //!< choosing it opens or closes the submenu
};

/**
 * @short The rows of the menu: the entries under `root`, with the ones of the
 * submenus in `open` right under their entry.
 *
 * Invisible entries are left out, and so are separators at the start and at
 * the end of a menu and one after another.
 */
std::vector<MenuRow> menu_rows(const MenuEntry& root,
                               const std::set<int>& open);

/**
 * @short The menu of a status icon, read from the program over
 * `com.canonical.dbusmenu`.
 *
 * `on_changed` is called when the menu has come and at every change of it.
 */
class DbusMenu {
  public:
    //! `bus` must live longer
    DbusMenu(tiny::dbus::Bus& bus, std::string service, std::string path);

    //! Tells the program that the menu is closed
    ~DbusMenu();

    DbusMenu(const DbusMenu&) = delete;
    DbusMenu& operator=(const DbusMenu&) = delete;

    //! Say that the menu is about to be shown and read it
    void load();

    //! A submenu is about to be shown: the program may fill it now
    void open_submenu(int id);

    //! The entry was chosen
    void click(int id, uint32_t timestamp);

    bool loaded() const { return is_loaded; }

    const MenuEntry& root() const { return menu; }

    std::function<void()> on_changed;
    //! The menu can't be read
    std::function<void()> on_failed;

  private:
    tiny::dbus::Message request(const char* member,
                                std::vector<tiny::dbus::Value> args) const;
    void about_to_show(int id, bool must_fetch);
    void fetch();
    void on_layout(const tiny::dbus::Message& reply);
    void fail() const;
    void event(int id, const char* what, uint32_t timestamp);

    tiny::dbus::Bus& bus;
    std::string service;
    std::string path;
    tiny::dbus::Scope scope;
    MenuEntry menu;
    bool is_loaded = false;
    bool fetching = false;
    bool again = false; //!< it changed while it was read
};

} // namespace tiny::wm
