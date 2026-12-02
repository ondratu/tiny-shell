#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "dbus/bus.h"
#include "wm/status_item.h"

namespace tiny::wm {

/**
 * @short The `org.kde.StatusNotifierWatcher` of the session bus and the items
 * that are registered with it: the icons of modern applications.
 *
 * The shell is the watcher and the only host. A program registers its item,
 * the properties are read, followed by the signals of the item, and the item
 * is gone when its program leaves the bus. This is the part without X; the
 * panel shows the items (`StatusTray`).
 */
class StatusNotifier {
  public:
    //! Items beyond this number are not taken, so a program can't fill the
    //! panel and the memory
    static constexpr size_t max_items = 64;

    //! Take the name of the watcher on `bus`, which must live longer.
    //! `icon_size` chooses the pictures of the items.
    StatusNotifier(tiny::dbus::Bus& bus, int icon_size);

    //! Gives the name back
    ~StatusNotifier();

    StatusNotifier(const StatusNotifier&) = delete;
    StatusNotifier& operator=(const StatusNotifier&) = delete;

    //! Whether the watcher is ours
    bool active() const { return owned; }

    //! The items in the order they came, also the ones that are not ready
    std::vector<const StatusItem*> items() const;

    const StatusItem* find(const std::string& key) const;

    tiny::dbus::Bus& get_bus() const { return bus; }

    //! An item is ready or changed
    std::function<void(const StatusItem&)> on_changed;
    std::function<void(const std::string& key)> on_removed;
    //! The watcher is not ours, there are no icons of modern applications.
    //! `problem` says why the name could not be asked for; "" when another
    //! watcher runs.
    std::function<void(const std::string& problem)> on_refused;

    /**
     * @short The click on the icon: `Activate`.
     *
     * `unsupported` is called when the item can't do it (the app indicators
     * only have a menu).
     */
    void activate(const std::string& key, int x, int y,
                  const std::function<void()>& unsupported);
    void secondary_activate(const std::string& key, int x, int y);
    //! Ask the program to show its own menu
    void context_menu(const std::string& key, int x, int y);
    void scroll(const std::string& key, int delta, bool horizontal);

  private:
    struct Entry {
        explicit Entry(tiny::dbus::Bus& bus_arg): scope(bus_arg) {}

        StatusItem item;
        tiny::dbus::Scope scope;
        bool asking = false; //!< the properties are asked for
        bool again = false;  //!< they changed meanwhile
    };

    tiny::dbus::Message on_call(const tiny::dbus::Message& call);
    tiny::dbus::Message on_property_call(const tiny::dbus::Message& call) const;
    tiny::dbus::Value property(const std::string& name) const;
    void add(const std::string& service, const std::string& path);
    void remove(const std::string& key);
    void refresh(const std::string& key);
    void on_item_signal(const std::string& key,
                        const tiny::dbus::Message& signal);
    void tell(const char* member, std::vector<tiny::dbus::Value> args = {});
    //! Call a method of the item with a place on the screen
    void call_item(const std::string& key, const char* method,
                   std::vector<tiny::dbus::Value> args,
                   const std::function<void()>& unsupported);
    Entry* entry(const std::string& key) const;

    tiny::dbus::Bus& bus;
    int icon_size;
    bool owned = false;
    tiny::dbus::Scope scope;
    std::vector<std::unique_ptr<Entry>> entries;
};

} // namespace tiny::wm
