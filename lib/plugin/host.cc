#ifdef TINY_HAVE_LUA

#include "plugin/host.h"

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

#include "plugin/dbus_binding.h"
#include "plugin/json.h"
#include "plugin/widgets.h"
#include "runner.h"
#include "spawn.h"
#include "text.h"
#include "wm/key_bindings.h"

#if LUA_VERSION_NUM < 503
#error "tiny-shell needs Lua 5.3 or newer"
#endif

namespace tiny::plugin {

namespace {

using namespace std::chrono_literals;

constexpr const char* widget_meta = "tiny.widget";
constexpr const char* dock_meta = "tiny.dock_button";
constexpr const char* timer_meta = "tiny.timer";
constexpr const char* watch_meta = "tiny.watch";
//! A function that runs longer than this is stopped
constexpr auto time_limit = 2s;
constexpr int hook_every = 100000; //!< VM instructions between the checks
constexpr int shortest_timer_ms = 10;
//! The longest delay of a timer or a program (30 days): a longer one, or one
//! that is not a number, would overflow the clock
constexpr long long longest_delay_ms = 30LL * 24 * 3600 * 1000;
constexpr size_t default_file_limit = size_t{1024} * 1024;

struct Plugin;

//! What the plugins share: the services and the configuration
struct HostState {
    HostServices services;
    wm::Config config;
    //! The connections of `tiny.dbus` (session, system), made when a plugin
    //! asks; before `running`, so the plugins go first
    std::shared_ptr<dbus::Bus> buses[2];
    //! Connections that are not used, let go from the loop (see `retire`)
    std::vector<std::shared_ptr<dbus::Bus>> retired;
    tiny::Timers::Id retire_timer = 0;
    std::vector<std::unique_ptr<Plugin>> running;
    std::map<std::string, std::string> errors;
    //! What was asked to run at the last `apply()`, to see what changed
    struct Attempt {
        std::string id;
        std::string dir;
        std::string version;
        std::map<std::string, std::string> values;
    };
    std::vector<Attempt> attempts;
    bool told_no_panel = false;
};

//! A widget of a plugin in the panel
struct Entry {
    std::unique_ptr<tiny::Widget> widget;
    PluginLabel* label = nullptr;       //!< the widget when it is a label
    PluginButton* button = nullptr;     //!< the widget when it is a button
    std::unique_ptr<PluginPopup> popup; //!< made at the first `popup()`
    //! The functions of the rows of the window that is shown, in the registry;
    //! the number of an action of a row is the place in this list
    std::vector<int> action_refs;
    bool icon_room = false; //!< made with an icon
    int click_ref = LUA_NOREF;
    int scroll_ref = LUA_NOREF;
};

//! An icon that a plugin put in the dock
struct DockEntry {
    int id = 0; //!< in the dock, 0 after `destroy()`
    wm::DockExtra look;
    int click_ref = LUA_NOREF;
    //! The function of every item of the menu, `LUA_NOREF` for a line that
    //! only shows something
    std::vector<int> item_refs;
};

struct Plugin {
    HostState* host = nullptr;
    PluginInfo info;
    int rank = 0; //!< its place in the panel: the lower, the nearer the edge
    lua_State* L = nullptr;
    std::unique_ptr<Runner> runner;
    std::unique_ptr<DbusBinding> dbus; //!< `tiny.dbus`
    std::vector<std::unique_ptr<Entry>> entries;
    std::vector<std::unique_ptr<DockEntry>> dock_entries;
    //! Widgets that were destroyed from inside of their own handler
    std::vector<std::unique_ptr<tiny::Widget>> graveyard;
    //! The timers: the id and the reference to the function in the registry
    std::map<Timers::Id, int> timers;
    int config_ref = LUA_NOREF; //!< `tiny.on_config`
    //! `tiny.on_key`: the keysym, the id of the grab and the function
    struct Key {
        int id = 0;
        int ref = LUA_NOREF;
    };
    std::map<KeySym, Key> keys;
    std::map<std::string, std::string> values; //!< the settings at the start
    int depth = 0; //!< the calls of Lua that are in progress
    std::chrono::steady_clock::time_point call_start;
    std::set<std::string> loading; //!< `require` in progress
};

#ifdef __linux__
constexpr const char* platform_name = "linux";
#elif defined(__FreeBSD__)
constexpr const char* platform_name = "freebsd";
#elif defined(__OpenBSD__)
constexpr const char* platform_name = "openbsd";
#elif defined(__NetBSD__)
constexpr const char* platform_name = "netbsd";
#elif defined(__DragonFly__)
constexpr const char* platform_name = "dragonfly";
#elif defined(__APPLE__)
constexpr const char* platform_name = "macos";
#else
constexpr const char* platform_name = "unknown";
#endif

const char plugin_key = 0; //!< the address is the key of the registry

Plugin& self(lua_State* L)
{
    lua_rawgetp(L, LUA_REGISTRYINDEX, &plugin_key);
    auto* plugin = static_cast<Plugin*>(lua_touserdata(L, -1));
    lua_pop(L, 1);
    return *plugin;
}

void log_line(HostState& host, const std::string& line)
{
    if (host.services.log) {
        host.services.log(line);
    } else {
        fprintf(stderr, "%s\n", line.c_str());
    }
}

void log_plugin(const Plugin& plugin, const std::string& text)
{
    log_line(*plugin.host,
             "tiny-shell: plugin " + plugin.info.id + ": " + text);
}

// ---- the buses of tiny.dbus ----

//! Let a connection go from the loop: it may be in a call of its own function
void retire_bus(HostState& host, std::shared_ptr<dbus::Bus> bus)
{
    host.retired.push_back(std::move(bus));
    if (host.retire_timer == 0) {
        host.retire_timer = host.services.timers->after(0ms, [&host] {
            host.retire_timer = 0;
            host.retired.clear();
        });
    }
}

//! The connection to the bus, shared by the plugins; a lost one is replaced
std::shared_ptr<dbus::Bus> shared_bus(HostState& host, dbus::BusType type,
                                      std::string& error)
{
    auto& slot = host.buses[type == dbus::BusType::System ? 1 : 0];
    if (slot && slot->connected()) {
        return slot;
    }
    std::unique_ptr<dbus::Bus> bus =
            host.services.connect_bus
                    ? host.services.connect_bus(type, error)
                    : dbus::connect(type, *host.services.timers,
                                    *host.services.watches, &error);
    if (!bus) {
        return nullptr;
    }
    if (slot) { // the plugins that hold it let it go from the loop
        retire_bus(host, std::move(slot));
    }
    slot = std::move(bus);
    return slot;
}

// ---- calling Lua ----

void time_hook(lua_State* L, lua_Debug*)
{
    const Plugin& plugin = self(L);
    if (std::chrono::steady_clock::now() - plugin.call_start > time_limit) {
        // From now on every instruction raises the error, so a `pcall` around
        // a loop does not swallow it for good (`call()` sets the pace again)
        lua_sethook(L, time_hook, LUA_MASKCOUNT, 1);
        luaL_error(L, "the plugin runs for too long (more than %d seconds)",
                   static_cast<int>(std::chrono::seconds(time_limit).count()));
    }
}

int traceback(lua_State* L)
{
    const char* message = lua_tostring(L, 1);
    if (message == nullptr) { // an error that is not a text
        message = "(an error that is not a text)";
    }
    luaL_traceback(L, L, message, 1);
    return 1;
}

//! Call the function under `nargs` arguments on the stack. False and the
//! error in the log when it fails; the results (`nresults`) stay on the stack.
bool call(Plugin& plugin, int nargs, int nresults)
{
    lua_State* L = plugin.L;
    const int base = lua_gettop(L) - nargs;
    lua_pushcfunction(L, traceback);
    lua_insert(L, base);
    if (plugin.depth++ == 0) {
        plugin.call_start = std::chrono::steady_clock::now();
        lua_sethook(L, time_hook, LUA_MASKCOUNT, hook_every);
    }
    const int status = lua_pcall(L, nargs, nresults, base);
    --plugin.depth;
    lua_remove(L, base);
    if (status != LUA_OK) {
        const char* message = lua_tostring(L, -1);
        log_plugin(plugin, message != nullptr ? message : "an error");
        lua_pop(L, 1);
        return false;
    }
    return true;
}

//! Call the function that is in the registry
bool call_ref(Plugin& plugin, int ref, int nargs_pushed = 0)
{
    // the arguments are already on the stack: put the function under them
    lua_State* L = plugin.L;
    lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
    if (nargs_pushed > 0) {
        lua_insert(L, lua_gettop(L) - nargs_pushed);
    }
    return call(plugin, nargs_pushed, 0);
}

// ---- helpers of the functions ----

// Raising an error in Lua jumps over the C++ objects that are alive (Lua is C),
// so the functions below that make objects (strings, vectors) never raise
// one: they push the message and return false (or -1 from a function of Lua),
// and the registered function, where nothing is alive, raises it.

//! Push an error and return -1, the result of a function that failed
int fail(lua_State* L, const char* message)
{
    lua_pushstring(L, message);
    return -1;
}

//! Raise the error that `fail()` pushed, or return the number of results
int finish(lua_State* L, int result)
{
    return result < 0 ? lua_error(L) : result;
}

//! The strings of the table at `index`, for a program to run; false and the
//! error pushed when the table is not right
bool string_list(lua_State* L, int index, std::vector<std::string>& list)
{
    if (!lua_istable(L, index)) {
        fail(L, "the program and its arguments are a table of strings");
        return false;
    }
    const auto size = luaL_len(L, index);
    for (lua_Integer i = 1; i <= size; ++i) {
        lua_rawgeti(L, index, i);
        if (lua_type(L, -1) != LUA_TSTRING) {
            lua_pop(L, 1);
            fail(L, "the program and its arguments are strings");
            return false;
        }
        size_t length = 0;
        const char* text = lua_tolstring(L, -1, &length);
        list.emplace_back(text, length);
        lua_pop(L, 1);
    }
    if (list.empty() || list.front().empty()) {
        fail(L, "the name of the program is missing");
        return false;
    }
    return true;
}

//! The text field `name` of the table at `index` goes to `value` (it is not
//! changed when there is none); false and the error pushed for another type
bool field_string(lua_State* L, int index, const char* name, std::string& value)
{
    lua_getfield(L, index, name);
    bool good = true;
    if (lua_type(L, -1) == LUA_TSTRING || lua_type(L, -1) == LUA_TNUMBER) {
        value = lua_tostring(L, -1); // a number is converted in a copy
    } else if (!lua_isnil(L, -1)) {
        good = false;
    }
    lua_pop(L, 1);
    if (!good) {
        lua_pushfstring(L, "%s must be a text", name);
    }
    return good;
}

//! A delay in milliseconds that a plugin asked for, from `lowest` to
//! `longest_delay_ms`; what is not a number is the lowest
std::chrono::milliseconds delay_of(lua_Number value, long long lowest)
{
    if (!(value >= static_cast<lua_Number>(lowest))) { // also NaN
        return std::chrono::milliseconds(lowest);
    }
    if (value > static_cast<lua_Number>(longest_delay_ms)) {
        return std::chrono::milliseconds(longest_delay_ms);
    }
    return std::chrono::milliseconds(static_cast<long long>(value));
}

// ---- tiny.log, tiny.setting, tiny.config, tiny.theme ----

int l_log(lua_State* L)
{
    std::string line;
    const int count = lua_gettop(L);
    for (int i = 1; i <= count; ++i) {
        size_t length = 0;
        const char* text = luaL_tolstring(L, i, &length);
        line += (i > 1 ? " " : "") + std::string(text, length);
        lua_pop(L, 1);
    }
    log_plugin(self(L), line);
    return 0;
}

int l_setting(lua_State* L)
{
    const Plugin& plugin = self(L);
    const std::string key = luaL_checkstring(L, 1);
    const SettingSpec* spec = plugin.info.find_setting(key);
    if (spec == nullptr) {
        lua_pushnil(L); // it is not in plugin.ini
        return 1;
    }
    const std::string value =
            setting_value(*spec, plugin.host->config, plugin.info.id);
    switch (spec->type) {
        case SettingType::Toggle:
            lua_pushboolean(L, value == "yes");
            break;
        case SettingType::Number: {
            const double number = strtod(value.c_str(), nullptr);
            if (number == std::floor(number) && std::fabs(number) < 1e15) {
                lua_pushinteger(L, static_cast<lua_Integer>(number));
            } else {
                lua_pushnumber(L, number);
            }
            break;
        }
        case SettingType::Choice:
        case SettingType::Text:
            lua_pushlstring(L, value.data(), value.size());
            break;
    }
    return 1;
}

int l_config(lua_State* L)
{
    luaL_checkstring(L, 1); // both before any object is made
    luaL_checkstring(L, 2);
    const std::string section = lua_tostring(L, 1);
    const std::string key = lua_tostring(L, 2);
    const auto& raw = self(L).host->config.raw;
    const auto it = raw.find({section, key});
    if (it == raw.end()) {
        lua_pushnil(L);
    } else {
        lua_pushlstring(L, it->second.data(), it->second.size());
    }
    return 1;
}

int l_theme(lua_State* L)
{
    const auto& theme = self(L).host->services.theme;
    const std::string style = theme ? theme() : "dark";
    lua_pushlstring(L, style.data(), style.size());
    return 1;
}

int l_theme_mode(lua_State* L)
{
    const auto& mode = self(L).host->services.theme_mode;
    const auto& theme = self(L).host->services.theme;
    std::string text = "dark";
    if (mode) {
        text = mode();
    } else if (theme) {
        text = theme();
    }
    lua_pushlstring(L, text.data(), text.size());
    return 1;
}

//! `tiny.set_theme("dark" | "light" | "auto")`: the colors of the shell change
//! at once; `tiny.theme()` gives the new one when this returns
int l_set_theme(lua_State* L)
{
    // a plain pointer: luaL_error may longjmp, which would skip a destructor
    const char* style = luaL_checkstring(L, 1);
    if (std::strcmp(style, "dark") != 0 && std::strcmp(style, "light") != 0 &&
        std::strcmp(style, "auto") != 0) {
        return luaL_error(L,
                          R"(the theme is "dark", "light" or "auto", not "%s")",
                          style);
    }
    const auto& set_theme = self(L).host->services.set_theme;
    if (set_theme) {
        set_theme(style);
    }
    return 0;
}

//! Whether the shell has the symbolic icon: a plugin that wants an icon that
//! a theme may not have asks first and uses another one
int l_has_icon(lua_State* L)
{
    const std::string name = luaL_checkstring(L, 1);
    const wm::SymbolicIcons* const icons = self(L).host->services.icons;
    lua_pushboolean(L, icons != nullptr && !name.empty() &&
                               !icons->find(name).empty());
    return 1;
}

int l_on_config(lua_State* L)
{
    Plugin& plugin = self(L);
    if (!lua_isnil(L, 1)) {
        luaL_checktype(L, 1, LUA_TFUNCTION);
    }
    luaL_unref(L, LUA_REGISTRYINDEX, plugin.config_ref);
    plugin.config_ref = LUA_NOREF;
    if (!lua_isnil(L, 1)) {
        lua_pushvalue(L, 1);
        plugin.config_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    return 0;
}

// ---- tiny.on_key ----

//! Give the key back to the shell
void release_key(Plugin& plugin, KeySym keysym)
{
    const auto it = plugin.keys.find(keysym);
    if (it == plugin.keys.end()) {
        return;
    }
    if (plugin.host->services.release_key) {
        plugin.host->services.release_key(it->second.id);
    }
    luaL_unref(plugin.L, LUA_REGISTRYINDEX, it->second.ref);
    plugin.keys.erase(it);
}

int on_key_impl(lua_State* L)
{
    Plugin& plugin = self(L);
    const char* name = lua_tostring(L, 1);
    const KeySym keysym = wm::KeyBindings::keysym_of(name);
    if (keysym == NoSymbol && std::strncmp(name, "XF86", 4) == 0) {
        // a newer key than the X library of this system knows: a plugin
        // made elsewhere still starts
        lua_pushboolean(L, 0);
        lua_pushstring(L, "the X library does not know the key");
        return 2;
    }
    if (!wm::KeyBindings::is_special(keysym)) {
        return fail(L, "not a special key (an XF86 keysym such as "
                       "XF86AudioRaiseVolume)");
    }
    if (lua_isnoneornil(L, 2)) {
        release_key(plugin, keysym);
        lua_pushboolean(L, 1);
        return 1;
    }
    const auto it = plugin.keys.find(keysym);
    if (it != plugin.keys.end()) { // the key is ours: only the function
        lua_pushvalue(L, 2);
        const int ref = luaL_ref(L, LUA_REGISTRYINDEX);
        luaL_unref(L, LUA_REGISTRYINDEX, it->second.ref);
        it->second.ref = ref;
        lua_pushboolean(L, 1);
        return 1;
    }
    const HostServices& services = plugin.host->services;
    std::string error = "the shell can't take keys";
    Plugin* const p = &plugin;
    const auto pressed = [p, keysym](bool repeat) {
        const auto key = p->keys.find(keysym); // the function of now
        if (key != p->keys.end()) {
            lua_pushboolean(p->L, repeat ? 1 : 0);
            call_ref(*p, key->second.ref, 1);
        }
    };
    const int id =
            services.grab_key ? services.grab_key(keysym, pressed, error) : 0;
    if (id == 0) {
        lua_pushboolean(L, 0);
        lua_pushlstring(L, error.data(), error.size());
        return 2;
    }
    lua_pushvalue(L, 2);
    plugin.keys[keysym] = {id, luaL_ref(L, LUA_REGISTRYINDEX)};
    lua_pushboolean(L, 1);
    return 1;
}

int l_on_key(lua_State* L)
{
    luaL_checkstring(L, 1); // raised here, before anything is made
    if (!lua_isnoneornil(L, 2)) {
        luaL_checktype(L, 2, LUA_TFUNCTION);
    }
    return finish(L, on_key_impl(L));
}

// ---- files and programs ----

int l_read_file(lua_State* L)
{
    const char* path = luaL_checkstring(L, 1);
    const lua_Integer asked =
            luaL_optinteger(L, 2, static_cast<lua_Integer>(default_file_limit));
    const size_t limit = asked < 0 ? 0 : static_cast<size_t>(asked);
    // not blocking: a FIFO without a writer must not stop the shell
    const int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    FILE* in = fd >= 0 ? fdopen(fd, "r") : nullptr;
    if (in == nullptr) {
        const int error = errno;
        if (fd >= 0) {
            close(fd);
        }
        lua_pushnil(L);
        lua_pushfstring(L, "%s: %s", path, strerror(error));
        return 2;
    }
    std::string text;
    char buffer[4096];
    int read_error = 0;           // a directory, EIO...
    while (text.size() < limit) { // /sys and /proc files have no size
        const size_t want = std::min(sizeof(buffer), limit - text.size());
        const size_t got = fread(buffer, 1, want, in);
        if (got < want && ferror(in) != 0) {
            read_error = errno;
        }
        text.append(buffer, got);
        if (got < want) {
            break;
        }
    }
    fclose(in);
    if (read_error != 0) {
        lua_pushnil(L);
        lua_pushfstring(L, "%s: %s", path, strerror(read_error));
        return 2;
    }
    lua_pushlstring(L, text.data(), text.size());
    return 1;
}

//! The names in a directory, sorted; nothing and the reason when it can't be
//! read
int l_list_dir(lua_State* L)
{
    const char* path = luaL_checkstring(L, 1);
    std::vector<std::string> names;
    int error = 0;
    if (!list_directory(path, names, &error)) {
        lua_pushnil(L);
        lua_pushfstring(L, "%s: %s", path, strerror(error));
        return 2;
    }
    lua_createtable(L, static_cast<int>(names.size()), 0);
    lua_Integer index = 1;
    for (const std::string& name : names) {
        lua_pushlstring(L, name.data(), name.size());
        lua_rawseti(L, -2, index++);
    }
    return 1;
}

int l_which(lua_State* L)
{
    const std::string name = luaL_checkstring(L, 1);
    if (name.empty()) {
        lua_pushnil(L);
        return 1;
    }
    if (name.find('/') != std::string::npos) {
        if (access(name.c_str(), X_OK) == 0) {
            lua_pushlstring(L, name.data(), name.size());
        } else {
            lua_pushnil(L);
        }
        return 1;
    }
    const char* path = getenv("PATH");
    for (const std::string& dir : split(path == nullptr ? "" : path, ':')) {
        std::string candidate = dir;
        candidate += '/';
        candidate += name;
        if (access(candidate.c_str(), X_OK) == 0) {
            lua_pushlstring(L, candidate.data(), candidate.size());
            return 1;
        }
    }
    lua_pushnil(L);
    return 1;
}

int launch_impl(lua_State* L)
{
    std::vector<std::string> argv;
    if (!string_list(L, 1, argv)) {
        return -1;
    }
    if (spawn(argv) < 0) {
        const int error = errno;
        lua_pushboolean(L, 0);
        lua_pushstring(L, strerror(error));
        return 2;
    }
    lua_pushboolean(L, 1);
    return 1;
}

int l_launch(lua_State* L)
{
    return finish(L, launch_impl(L));
}

//! The function `ref` is called with `result` later, from the loop
void push_result(lua_State* L, const RunResult& result,
                 const std::string& error)
{
    lua_createtable(L, 0, 6);
    lua_pushboolean(L, result.ok ? 1 : 0);
    lua_setfield(L, -2, "ok");
    lua_pushinteger(L, result.status);
    lua_setfield(L, -2, "status");
    lua_pushlstring(L, result.output.data(), result.output.size());
    lua_setfield(L, -2, "stdout");
    lua_pushboolean(L, result.timed_out ? 1 : 0);
    lua_setfield(L, -2, "timed_out");
    lua_pushboolean(L, result.truncated ? 1 : 0);
    lua_setfield(L, -2, "truncated");
    if (!error.empty()) {
        lua_pushlstring(L, error.data(), error.size());
        lua_setfield(L, -2, "error");
    }
}

int exec_impl(lua_State* L)
{
    Plugin& plugin = self(L);
    if (!lua_isfunction(L, 2)) {
        return fail(L, "the second argument is a function");
    }
    std::vector<std::string> argv;
    if (!string_list(L, 1, argv)) {
        return -1;
    }
    Runner::Options options;
    if (lua_istable(L, 3)) {
        lua_getfield(L, 3, "timeout");
        if (lua_isnumber(L, -1)) {
            options.timeout = delay_of(lua_tonumber(L, -1), 1);
        }
        lua_pop(L, 1);
        if (!field_string(L, 3, "stdin", options.input)) {
            return -1;
        }
    }
    lua_pushvalue(L, 2);
    const int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    Plugin* const p = &plugin;
    const bool started = plugin.runner->run(
            argv,
            [p, ref](const RunResult& result) {
                push_result(p->L, result, "");
                call_ref(*p, ref, 1);
                luaL_unref(p->L, LUA_REGISTRYINDEX, ref);
            },
            options);
    std::fill(options.input.begin(), options.input.end(), '\0'); // a password
    if (!started) {
        // told later, as when the program had run: the function is never
        // called while the plugin is still in the call that asked for it
        const std::string error = strerror(errno);
        auto id = std::make_shared<Timers::Id>(0);
        *id = plugin.host->services.timers->after(0ms, [p, ref, error, id] {
            p->timers.erase(*id);
            push_result(p->L, RunResult{}, error);
            call_ref(*p, ref, 1);
            luaL_unref(p->L, LUA_REGISTRYINDEX, ref);
        });
        plugin.timers[*id] = LUA_NOREF; // the function is freed by the timer
    }
    return 0;
}

int l_exec(lua_State* L)
{
    return finish(L, exec_impl(L));
}

// ---- programs that go on ----

//! The functions of `tiny.watch`, freed with the program that calls them
struct WatchRefs {
    lua_State* L;
    int line;
    int end;

    WatchRefs(lua_State* state, int line_ref, int end_ref):
        L(state), line(line_ref), end(end_ref)
    {}
    WatchRefs(const WatchRefs&) = delete;
    WatchRefs& operator=(const WatchRefs&) = delete;
    ~WatchRefs()
    {
        luaL_unref(L, LUA_REGISTRYINDEX, line);
        luaL_unref(L, LUA_REGISTRYINDEX, end);
    }
};

int watch_impl(lua_State* L)
{
    Plugin& plugin = self(L);
    if (!lua_isfunction(L, 2)) {
        return fail(L, "the second argument is a function");
    }
    if (!lua_isnoneornil(L, 3) && !lua_isfunction(L, 3)) {
        return fail(L, "the third argument is a function");
    }
    std::vector<std::string> argv;
    if (!string_list(L, 1, argv)) {
        return -1;
    }
    lua_settop(L, 3);
    const int end_ref = luaL_ref(L, LUA_REGISTRYINDEX); // LUA_REFNIL for none
    lua_pushvalue(L, 2);
    const int line_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    const auto refs = std::make_shared<WatchRefs>(plugin.L, line_ref, end_ref);

    Plugin* const p = &plugin;
    const unsigned long id = plugin.runner->watch(
            argv,
            [p, refs](const std::string& line) {
                lua_pushlstring(p->L, line.data(), line.size());
                call_ref(*p, refs->line, 1);
            },
            [p, refs](const RunResult&) {
                if (refs->end != LUA_REFNIL) {
                    call_ref(*p, refs->end);
                }
            });
    if (id == 0) {
        const int error = errno;
        lua_pushnil(L);
        lua_pushstring(L, strerror(error));
        return 2;
    }
    auto* handle = static_cast<unsigned long*>(
            lua_newuserdata(L, sizeof(unsigned long)));
    *handle = id;
    luaL_setmetatable(L, watch_meta);
    return 1;
}

int l_watch(lua_State* L)
{
    return finish(L, watch_impl(L));
}

int l_watch_stop(lua_State* L)
{
    const auto id =
            *static_cast<unsigned long*>(luaL_checkudata(L, 1, watch_meta));
    self(L).runner->stop(id);
    return 0;
}

// ---- timers ----

//! The timer of a function; `every` is repeated
int start_timer(lua_State* L, bool every)
{
    Plugin& plugin = self(L);
    const lua_Number asked = luaL_checknumber(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    const auto delay = delay_of(asked, shortest_timer_ms);
    lua_pushvalue(L, 2);
    const int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    Plugin* const p = &plugin;
    auto id = std::make_shared<Timers::Id>(0);
    const auto fire = [p, ref, id, every] {
        if (!every) {
            p->timers.erase(*id);
        }
        call_ref(*p, ref);
        if (!every) {
            luaL_unref(p->L, LUA_REGISTRYINDEX, ref);
        }
    };
    Timers& timers = *plugin.host->services.timers;
    *id = every ? timers.every(delay, fire) : timers.after(delay, fire);
    plugin.timers[*id] = ref;

    auto* handle =
            static_cast<Timers::Id*>(lua_newuserdata(L, sizeof(Timers::Id)));
    *handle = *id;
    luaL_setmetatable(L, timer_meta);
    return 1;
}

int l_after(lua_State* L)
{
    return start_timer(L, false);
}

int l_every(lua_State* L)
{
    return start_timer(L, true);
}

int l_timer_cancel(lua_State* L)
{
    Plugin& plugin = self(L);
    const Timers::Id id =
            *static_cast<Timers::Id*>(luaL_checkudata(L, 1, timer_meta));
    const auto it = plugin.timers.find(id);
    if (it != plugin.timers.end()) {
        plugin.host->services.timers->cancel(id);
        luaL_unref(L, LUA_REGISTRYINDEX, it->second);
        plugin.timers.erase(it);
    }
    return 0;
}

// ---- widgets of the panel ----

Entry* check_entry(lua_State* L, int index)
{
    return *static_cast<Entry**>(luaL_checkudata(L, index, widget_meta));
}

//! Whether the field `name` of the table at `index` is a function or is not
//! there; the error pushed when it is something else
bool field_optional_function(lua_State* L, int index, const char* name)
{
    lua_getfield(L, index, name);
    const bool good = lua_isnil(L, -1) || lua_isfunction(L, -1);
    lua_pop(L, 1);
    if (!good) {
        lua_pushfstring(L, "%s must be a function", name);
    }
    return good;
}

//! The function in the field `name` of the table at `index`, kept in the
//! registry; `LUA_NOREF` when there is none
int field_function(lua_State* L, int index, const char* name)
{
    lua_getfield(L, index, name);
    if (lua_isfunction(L, -1)) {
        return luaL_ref(L, LUA_REGISTRYINDEX);
    }
    lua_pop(L, 1);
    return LUA_NOREF;
}

int make_widget_impl(lua_State* L, bool button)
{
    Plugin& plugin = self(L);
    wm::Panel* const panel = plugin.host->services.panel;
    if (panel == nullptr || !panel->get_realized()) {
        return fail(L, "the panel is not there");
    }
    if (!lua_istable(L, 1)) {
        return fail(
                L,
                "a table is expected: {text = ..., sample = ..., icon = ...}");
    }
    std::string text;
    std::string sample;
    ItemIcon icon;
    if (!field_string(L, 1, "text", text) ||
        !field_string(L, 1, "sample", sample) ||
        !field_string(L, 1, "icon", icon.name) ||
        !field_string(L, 1, "icon_under", icon.under) ||
        (button && (!field_optional_function(L, 1, "on_click") ||
                    !field_optional_function(L, 1, "on_scroll")))) {
        return -1;
    }
    icon.icons = plugin.host->services.icons;
    lua_getfield(L, 1, "icon");
    icon.room = !lua_isnil(L, -1) || !icon.under.empty();
    lua_pop(L, 1);

    auto entry = std::make_unique<Entry>();
    Entry* const raw = entry.get();
    raw->icon_room = icon.room;
    if (button) {
        auto widget = std::make_unique<PluginButton>(text, sample, icon);
        raw->button = widget.get();
        raw->widget = std::move(widget);
        Plugin* const p = &plugin;
        raw->button->on_click.connect([p, raw](const XEvent&) {
            if (raw->click_ref != LUA_NOREF) {
                call_ref(*p, raw->click_ref);
            }
        });
        raw->button->on_wheel = [p, raw](int step) {
            if (raw->scroll_ref != LUA_NOREF) {
                lua_pushinteger(p->L, step);
                call_ref(*p, raw->scroll_ref, 1);
            }
        };
    } else {
        auto widget = std::make_unique<PluginLabel>(text, sample, icon);
        raw->label = widget.get();
        raw->widget = std::move(widget);
    }
    panel->add_applet(raw->widget.get(),
                      plugin.info.status ? wm::PanelGroup::Indicators
                                         : wm::PanelGroup::Plugins,
                      plugin.rank, plugin.info.name, [raw] {
                          if (raw->popup != nullptr) {
                              raw->popup->unmap();
                          }
                      });
    raw->widget->set_events();
    plugin.entries.push_back(std::move(entry));

    if (button) {
        raw->click_ref = field_function(L, 1, "on_click");
        raw->scroll_ref = field_function(L, 1, "on_scroll");
    }
    auto** handle = static_cast<Entry**>(lua_newuserdata(L, sizeof(Entry*)));
    *handle = raw;
    luaL_setmetatable(L, widget_meta);
    return 1;
}

int l_label(lua_State* L)
{
    return finish(L, make_widget_impl(L, false));
}

int l_button(lua_State* L)
{
    return finish(L, make_widget_impl(L, true));
}

int l_widget_set_text(lua_State* L)
{
    Entry* entry = check_entry(L, 1);
    const std::string text = luaL_checkstring(L, 2);
    // a widget that is told what it shows already is not drawn again
    if (entry->label != nullptr && entry->label->get_text() != text) {
        entry->label->set_text(text);
    } else if (entry->button != nullptr && entry->button->get_text() != text) {
        entry->button->set_text(text);
    }
    return 0;
}

int l_widget_get_text(lua_State* L)
{
    const Entry* entry = check_entry(L, 1);
    std::string text;
    if (entry->label != nullptr) {
        text = entry->label->get_text();
    } else if (entry->button != nullptr) {
        text = entry->button->get_text();
    }
    lua_pushlstring(L, text.data(), text.size());
    return 1;
}

int l_widget_set_visible(lua_State* L)
{
    const Entry* entry = check_entry(L, 1);
    luaL_checkany(L, 2);
    if (entry->widget != nullptr) {
        self(L).host->services.panel->set_applet_shown(
                entry->widget.get(), lua_toboolean(L, 2) != 0);
    }
    return 0;
}

//! Which of the references of an entry to a function of Lua
using HandlerRef = int Entry::*;

//! Replace the function of the button that `ref` points to with the second
//! argument; nil only removes it
int set_handler(lua_State* L, HandlerRef ref, const char* of_label)
{
    Entry* entry = check_entry(L, 1);
    if (entry->widget == nullptr) {
        return luaL_error(L, "the widget was destroyed");
    }
    if (entry->button == nullptr) {
        return luaL_error(L, "a label can't be %s, use tiny.panel.button",
                          of_label);
    }
    if (!lua_isnil(L, 2)) {
        luaL_checktype(L, 2, LUA_TFUNCTION);
    }
    luaL_unref(L, LUA_REGISTRYINDEX, entry->*ref);
    entry->*ref = LUA_NOREF;
    if (!lua_isnil(L, 2)) {
        lua_pushvalue(L, 2);
        entry->*ref = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    return 0;
}

int l_widget_on_click(lua_State* L)
{
    return set_handler(L, &Entry::click_ref, "clicked");
}

int l_widget_on_scroll(lua_State* L)
{
    return set_handler(L, &Entry::scroll_ref, "scrolled");
}

int l_widget_set_icon_impl(lua_State* L)
{
    Entry* entry = check_entry(L, 1);
    std::string name;
    std::string under;
    for (int i = 2; i <= 3; ++i) {
        if (!lua_isnoneornil(L, i) && lua_type(L, i) != LUA_TSTRING) {
            return fail(L, "the name of an icon is a text or nil");
        }
    }
    if (lua_isstring(L, 2) != 0) {
        name = lua_tostring(L, 2);
    }
    if (lua_isstring(L, 3) != 0) {
        under = lua_tostring(L, 3);
    }
    if (!entry->icon_room) {
        return fail(L, "the widget was made without an icon: give `icon` "
                       "(it may be empty) to tiny.panel.label or button");
    }
    if (entry->label != nullptr) {
        entry->label->set_icon(name, under);
    } else if (entry->button != nullptr) {
        entry->button->set_icon(name, under);
    }
    return 0;
}

int l_widget_set_icon(lua_State* L)
{
    return finish(L, l_widget_set_icon_impl(L));
}

constexpr int popup_max_sections = 8;
constexpr int popup_max_rows = 40;
constexpr int popup_max_samples = 8;
constexpr int popup_max_faders = 24;

// The readers below leave the message on the top of the stack when they
// return false (the rest of the stack is dropped by the error)

//! The true or false field `name` of the table at `index` goes to `value`
bool field_flag(lua_State* L, int index, const char* name, bool& value)
{
    lua_getfield(L, index, name);
    bool good = true;
    if (lua_type(L, -1) == LUA_TBOOLEAN) {
        value = lua_toboolean(L, -1) != 0;
    } else if (!lua_isnil(L, -1)) {
        good = false;
    }
    lua_pop(L, 1);
    if (!good) {
        lua_pushfstring(L, "%s must be true or false", name);
    }
    return good;
}

//! The number in the field `name` of the table at `index` goes to `value`
//! (nothing when there is none); false and the error pushed for another type
bool field_number(lua_State* L, int index, const char* name,
                  std::optional<double>& value)
{
    lua_getfield(L, index, name);
    bool good = true;
    if (lua_type(L, -1) == LUA_TNUMBER) {
        value = lua_tonumber(L, -1);
    } else if (!lua_isnil(L, -1)) {
        good = false;
    }
    lua_pop(L, 1);
    if (!good) {
        lua_pushfstring(L, "%s must be a number", name);
    }
    return good;
}

//! The function in the field `name` of the table at `index` (of a row or of a
//! fader) is kept in the registry (`refs`) and `number` gets its place in it
bool field_action(lua_State* L, int index, const char* name, int& number,
                  std::vector<int>& refs)
{
    lua_getfield(L, index, name);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return true;
    }
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 1);
        lua_pushfstring(L, "%s must be a function", name);
        return false;
    }
    number = static_cast<int>(refs.size());
    refs.push_back(luaL_ref(L, LUA_REGISTRYINDEX)); // takes the function
    return true;
}

//! `on_click` or `on_submit` of a row: one of them at most
bool row_action(lua_State* L, int index, PopupRow& row, std::vector<int>& refs)
{
    int submit = -1;
    if (!field_action(L, index, "on_click", row.action, refs) ||
        !field_action(L, index, "on_submit", submit, refs)) {
        return false;
    }
    if (submit >= 0) {
        if (row.action >= 0) {
            fail(L, "a row has on_click or on_submit, not both");
            return false;
        }
        row.action = submit;
    }
    return true;
}

bool read_row(lua_State* L, int index, PopupRow& row, std::vector<int>& refs)
{
    if (!lua_istable(L, index)) {
        fail(L, "a row must be a table {icon, label, value}");
        return false;
    }
    return field_string(L, index, "icon", row.icon) &&
           field_string(L, index, "label", row.label) &&
           field_string(L, index, "value", row.value) &&
           field_string(L, index, "badge", row.badge) &&
           field_string(L, index, "id", row.id) &&
           field_flag(L, index, "entry", row.entry) &&
           field_flag(L, index, "secret", row.secret) &&
           field_flag(L, index, "dim", row.dim) &&
           field_flag(L, index, "marked", row.marked) &&
           row_action(L, index, row, refs);
}

bool read_fader(lua_State* L, int index, PopupFader& fader,
                std::vector<int>& refs)
{
    if (!lua_istable(L, index)) {
        fail(L, "a fader must be a table {label, level}");
        return false;
    }
    std::optional<double> level;
    std::optional<double> balance;
    if (!field_string(L, index, "label", fader.label) ||
        !field_string(L, index, "id", fader.id) ||
        !field_string(L, index, "tooltip", fader.tooltip) ||
        !field_string(L, index, "icon", fader.icon) ||
        !field_string(L, index, "muted_icon", fader.muted_icon) ||
        !field_number(L, index, "level", level) ||
        !field_number(L, index, "balance", balance) ||
        !field_flag(L, index, "muted", fader.muted) ||
        !field_flag(L, index, "dim", fader.dim) ||
        !field_flag(L, index, "divider", fader.divider) ||
        !field_action(L, index, "on_level", fader.on_level, refs) ||
        !field_action(L, index, "on_balance", fader.on_balance, refs) ||
        !field_action(L, index, "on_mute", fader.on_mute, refs) ||
        !field_action(L, index, "on_label", fader.on_label, refs)) {
        return false;
    }
    // what is not a number is zero; a level over 1 is kept, it is shown full
    const auto kept = [](double value, double lowest, double highest) {
        return std::isnan(value) ? 0.0
                                 : std::max(lowest, std::min(value, highest));
    };
    fader.level = kept(level.value_or(0), 0, 10);
    if (balance) {
        fader.balance = kept(*balance, -1, 1);
    }
    return true;
}

//! The list in the field `name` of a section, at most `limit` of it, each read
//! by `read`
template <class Item, class Read>
bool read_list(lua_State* L, int index, const char* name, int limit,
               const char* too_many, std::vector<Item>& list, Read read)
{
    lua_getfield(L, index, name);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return true;
    }
    if (!lua_istable(L, -1)) {
        lua_pushfstring(L, "%s must be a table", name);
        return false;
    }
    const auto count = static_cast<lua_Integer>(lua_rawlen(L, -1));
    if (count > limit) {
        fail(L, too_many);
        return false;
    }
    for (lua_Integer i = 1; i <= count; ++i) {
        lua_rawgeti(L, -1, i);
        Item item;
        if (!read(L, lua_gettop(L), item)) {
            return false;
        }
        list.push_back(std::move(item));
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return true;
}

bool read_section(lua_State* L, int index, PopupSection& section,
                  std::vector<int>& refs)
{
    if (!lua_istable(L, index)) {
        fail(L, "a section must be a table {heading, rows, faders}");
        return false;
    }
    return field_string(L, index, "heading", section.heading) &&
           read_list(L, index, "faders", popup_max_faders,
                     "too many faders in a section", section.faders,
                     [&refs](lua_State* state, int at, PopupFader& fader) {
                         return read_fader(state, at, fader, refs);
                     }) &&
           read_list(L, index, "rows", popup_max_rows,
                     "too many rows in a section", section.rows,
                     [&refs](lua_State* state, int at, PopupRow& row) {
                         return read_row(state, at, row, refs);
                     });
}

bool read_popup(lua_State* L, int index, PopupContent& content,
                std::vector<int>& refs)
{
    if (!lua_istable(L, index)) {
        fail(L, "a table is expected: {title = ..., sections = ...}");
        return false;
    }
    if (!field_string(L, index, "icon", content.icon) ||
        !field_string(L, index, "title", content.title) ||
        !field_string(L, index, "subtitle", content.subtitle) ||
        !field_string(L, index, "value", content.value) ||
        !read_list(L, index, "value_samples", popup_max_samples,
                   "too many value_samples", content.value_samples,
                   [](lua_State* state, int at, std::string& sample) {
                       if (lua_type(state, at) != LUA_TSTRING) {
                           fail(state, "value_samples must be strings");
                           return false;
                       }
                       sample = lua_tostring(state, at);
                       return true;
                   })) {
        return false;
    }
    lua_getfield(L, index, "sections");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return true;
    }
    if (!lua_istable(L, -1)) {
        fail(L, "sections must be a table");
        return false;
    }
    const auto count = static_cast<lua_Integer>(lua_rawlen(L, -1));
    if (count > popup_max_sections) {
        fail(L, "too many sections");
        return false;
    }
    for (lua_Integer i = 1; i <= count; ++i) {
        lua_rawgeti(L, -1, i);
        PopupSection section;
        if (!read_section(L, lua_gettop(L), section, refs)) {
            return false;
        }
        content.sections.push_back(std::move(section));
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return true;
}

int l_widget_popup_impl(lua_State* L)
{
    const Plugin& plugin = self(L);
    Entry* entry = check_entry(L, 1);
    const wm::Panel* const panel = plugin.host->services.panel;
    if (entry->widget == nullptr || panel == nullptr) {
        return fail(L, "the widget was destroyed");
    }
    PopupContent content;
    std::vector<int> refs;
    const auto drop = [L, &refs] {
        for (const int ref : refs) {
            luaL_unref(L, LUA_REGISTRYINDEX, ref);
        }
    };
    if (!read_popup(L, 2, content, refs)) {
        drop();
        return -1;
    }
    int fields = 0;
    for (const PopupSection& section : content.sections) {
        fields += static_cast<int>(
                std::count_if(section.rows.begin(), section.rows.end(),
                              [](const PopupRow& r) { return r.entry; }));
    }
    if (fields > 1) {
        drop();
        return fail(L, "a window has one row with an entry at most");
    }
    for (const int ref : entry->action_refs) {
        luaL_unref(L, LUA_REGISTRYINDEX, ref);
    }
    entry->action_refs = std::move(refs);
    if (entry->popup == nullptr) {
        entry->popup =
                std::make_unique<PluginPopup>(plugin.host->services.icons);
        entry->popup->realize(panel->get_parent_window());
        entry->popup->set_events();
        Plugin* const p = &self(L);
        Entry* const raw = entry;
        entry->popup->on_anchor_wheel = [raw](int step) {
            if (raw->button != nullptr && raw->button->on_wheel) {
                raw->button->on_wheel(step);
            }
        };
        entry->popup->set_fader_action([p, raw](int number, FaderPart part,
                                                double value) {
            if (number < 0 ||
                static_cast<size_t>(number) >= raw->action_refs.size()) {
                return;
            }
            const int ref = raw->action_refs[static_cast<size_t>(number)];
            if (part == FaderPart::Label) { // a click, with nothing to tell
                call_ref(*p, ref, 0);
                return;
            }
            if (part == FaderPart::Mute) {
                lua_pushboolean(p->L, value != 0 ? 1 : 0);
            } else {
                lua_pushnumber(p->L, value);
            }
            call_ref(*p, ref, 1);
        });
        entry->popup->set_action([p, raw](int number, const std::string& text) {
            if (number < 0 ||
                static_cast<size_t>(number) >= raw->action_refs.size()) {
                return;
            }
            lua_pushlstring(p->L, text.data(), text.size());
            call_ref(*p, raw->action_refs[static_cast<size_t>(number)], 1);
        });
    }
    // a widget that is not in the panel has nothing to open the window under
    if (panel->has_place(entry->widget.get())) {
        entry->popup->open(content, entry->widget->get_window(),
                           panel->get_window());
    }
    return 0;
}

int l_widget_popup(lua_State* L)
{
    return finish(L, l_widget_popup_impl(L));
}

int l_widget_popup_open(lua_State* L)
{
    const Entry* entry = check_entry(L, 1);
    lua_pushboolean(L, entry->popup != nullptr && entry->popup->get_maped());
    return 1;
}

int l_widget_close_popup(lua_State* L)
{
    Entry* entry = check_entry(L, 1);
    if (entry->popup != nullptr) {
        entry->popup->unmap();
    }
    return 0;
}

//! Take the widget out of the panel. It may be destroyed from its own click,
//! so it is deleted a moment later.
void remove_widget(Plugin& plugin, Entry& entry)
{
    if (entry.widget == nullptr) {
        return;
    }
    plugin.host->services.panel->remove(entry.widget.get());
    entry.widget->unmap();
    luaL_unref(plugin.L, LUA_REGISTRYINDEX, entry.click_ref);
    entry.click_ref = LUA_NOREF;
    luaL_unref(plugin.L, LUA_REGISTRYINDEX, entry.scroll_ref);
    entry.scroll_ref = LUA_NOREF;
    entry.label = nullptr;
    entry.button = nullptr;
    for (const int ref : entry.action_refs) {
        luaL_unref(plugin.L, LUA_REGISTRYINDEX, ref);
    }
    entry.action_refs.clear();
    if (entry.popup != nullptr) { // it may be the popup that called us
        entry.popup->unmap();
        plugin.graveyard.push_back(std::move(entry.popup));
    }
    plugin.graveyard.push_back(std::move(entry.widget));
    Plugin* const p = &plugin;
    auto id = std::make_shared<Timers::Id>(0);
    *id = plugin.host->services.timers->after(0ms, [p, id] {
        p->timers.erase(*id);
        p->graveyard.clear();
    });
    plugin.timers[*id] = LUA_NOREF;
}

int l_widget_destroy(lua_State* L)
{
    remove_widget(self(L), *check_entry(L, 1));
    return 0;
}

// ---- icons of the dock ----

//! The most items that the menu of an icon has
constexpr size_t dock_max_items = 12;

DockEntry* check_dock_entry(lua_State* L, int index)
{
    return *static_cast<DockEntry**>(luaL_checkudata(L, index, dock_meta));
}

void free_item_refs(lua_State* L, DockEntry& entry)
{
    for (const int ref : entry.item_refs) {
        luaL_unref(L, LUA_REGISTRYINDEX, ref);
    }
    entry.item_refs.clear();
    entry.look.items.clear();
}

//! The items of the menu in the table at `index` (`{text, on_click}`): the
//! texts go to `look` and the functions to `refs`; false and the error pushed
//! when the table is not right. The functions that were read are in the
//! registry also when it fails, so the caller frees `refs` in any case.
bool read_menu(lua_State* L, int index, wm::DockExtra& look,
               std::vector<int>& refs)
{
    if (!lua_istable(L, index)) {
        fail(L, "the menu is a table of {text = ..., on_click = ...}");
        return false;
    }
    const auto size = luaL_len(L, index);
    if (size < 0 || static_cast<size_t>(size) > dock_max_items) {
        fail(L, "the menu has too many items");
        return false;
    }
    for (lua_Integer i = 1; i <= size; ++i) {
        lua_rawgeti(L, index, i);
        const int item = lua_gettop(L);
        if (!lua_istable(L, item)) {
            fail(L, "an item of the menu is a table {text, on_click}");
            return false;
        }
        std::string text;
        if (!field_string(L, item, "text", text) ||
            !field_optional_function(L, item, "on_click")) {
            return false;
        }
        if (text.empty()) {
            fail(L, "an item of the menu needs a text");
            return false;
        }
        look.items.push_back(std::move(text));
        refs.push_back(field_function(L, item, "on_click"));
        lua_settop(L, item - 1);
    }
    return true;
}

//! Read the fields that `tiny.dock.button` and `set` share; the fields that
//! are not there are left as they are. The error is on the top when it fails.
bool read_dock_look(lua_State* L, int index, wm::DockExtra& look,
                    std::vector<int>& refs, bool& menu_given)
{
    if (!field_string(L, index, "icon", look.icon) ||
        !field_string(L, index, "title", look.title) ||
        !field_flag(L, index, "marked", look.marked)) {
        return false;
    }
    lua_getfield(L, index, "menu");
    menu_given = !lua_isnil(L, -1);
    if (menu_given) {
        look.items.clear();
        if (!read_menu(L, lua_gettop(L), look, refs)) {
            return false;
        }
    }
    lua_pop(L, 1);
    return true;
}

int make_dock_button_impl(lua_State* L)
{
    Plugin& plugin = self(L);
    wm::Dock* const dock = plugin.host->services.dock;
    if (dock == nullptr || !dock->get_realized()) {
        return fail(L, "the dock is not there");
    }
    if (!lua_istable(L, 1)) {
        return fail(L, "a table is expected: {icon = ..., title = ..., "
                       "on_click = ..., menu = ...}");
    }
    if (!field_optional_function(L, 1, "on_click")) {
        return -1;
    }
    auto entry = std::make_unique<DockEntry>();
    DockEntry* const raw = entry.get();
    bool menu_given = false;
    std::vector<int> refs;
    if (!read_dock_look(L, 1, raw->look, refs, menu_given)) {
        for (const int ref : refs) {
            luaL_unref(L, LUA_REGISTRYINDEX, ref);
        }
        return -1;
    }
    raw->item_refs = std::move(refs);
    raw->click_ref = field_function(L, 1, "on_click");

    Plugin* const p = &plugin;
    raw->id = dock->add_extra(
            raw->look,
            [p, raw] {
                if (raw->click_ref != LUA_NOREF) {
                    call_ref(*p, raw->click_ref);
                }
            },
            [p, raw](size_t number) {
                if (number < raw->item_refs.size() &&
                    raw->item_refs[number] != LUA_NOREF) {
                    call_ref(*p, raw->item_refs[number]);
                }
            });
    plugin.dock_entries.push_back(std::move(entry));

    auto** handle =
            static_cast<DockEntry**>(lua_newuserdata(L, sizeof(DockEntry*)));
    *handle = raw;
    luaL_setmetatable(L, dock_meta);
    return 1;
}

int l_dock_button(lua_State* L)
{
    return finish(L, make_dock_button_impl(L));
}

//! `w:set{...}`: change any of `icon`, `title`, `marked` and `menu` at once
int dock_set_impl(lua_State* L)
{
    const Plugin& plugin = self(L);
    DockEntry* const entry = check_dock_entry(L, 1);
    if (entry->id == 0) {
        return fail(L, "the icon was destroyed");
    }
    if (!lua_istable(L, 2)) {
        return fail(L, "a table is expected: {icon = ..., title = ..., "
                       "marked = ..., menu = ...}");
    }
    wm::DockExtra look = entry->look;
    std::vector<int> refs;
    bool menu_given = false;
    if (!read_dock_look(L, 2, look, refs, menu_given)) {
        for (const int ref : refs) {
            luaL_unref(L, LUA_REGISTRYINDEX, ref);
        }
        return -1;
    }
    if (menu_given) {
        free_item_refs(L, *entry);
        entry->item_refs = std::move(refs);
    }
    entry->look = look;
    plugin.host->services.dock->set_extra(entry->id, look);
    return 0;
}

int l_dock_set(lua_State* L)
{
    return finish(L, dock_set_impl(L));
}

int l_dock_on_click(lua_State* L)
{
    DockEntry* const entry = check_dock_entry(L, 1);
    if (entry->id == 0) {
        return luaL_error(L, "the icon was destroyed");
    }
    if (!lua_isnil(L, 2)) {
        luaL_checktype(L, 2, LUA_TFUNCTION);
    }
    luaL_unref(L, LUA_REGISTRYINDEX, entry->click_ref);
    entry->click_ref = LUA_NOREF;
    if (!lua_isnil(L, 2)) {
        lua_pushvalue(L, 2);
        entry->click_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    return 0;
}

void remove_dock_entry(Plugin& plugin, DockEntry& entry)
{
    if (entry.id != 0) {
        plugin.host->services.dock->remove_extra(entry.id);
        entry.id = 0;
    }
    luaL_unref(plugin.L, LUA_REGISTRYINDEX, entry.click_ref);
    entry.click_ref = LUA_NOREF;
    free_item_refs(plugin.L, entry);
}

int l_dock_destroy(lua_State* L)
{
    remove_dock_entry(self(L), *check_dock_entry(L, 1));
    return 0;
}

// ---- tiny.osd ----

//! The longest time that the on-screen display stays
constexpr long long longest_osd_ms = 10000;
constexpr long long shortest_osd_ms = 100;

int osd_impl(lua_State* L)
{
    const HostState& host = *self(L).host;
    if (!lua_istable(L, 1)) {
        return fail(L, "a table is expected: {icon = ..., level = ...}");
    }
    wm::OsdContent content;
    std::optional<double> time;
    if (!field_string(L, 1, "icon", content.icon) ||
        !field_string(L, 1, "icon_under", content.icon_under) ||
        !field_string(L, 1, "text", content.text) ||
        !field_number(L, 1, "level", content.level) ||
        !field_number(L, 1, "time", time)) {
        return -1;
    }
    std::chrono::milliseconds stays = wm::Osd::default_time;
    if (time) {
        stays = std::min(delay_of(*time, shortest_osd_ms),
                         std::chrono::milliseconds(longest_osd_ms));
    }
    if (host.services.show_osd) {
        host.services.show_osd(content, stays);
    }
    return 0;
}

int l_osd(lua_State* L)
{
    return finish(L, osd_impl(L));
}

// ---- tiny.can_sleep, tiny.sleep ----

//! The name of the action; an error for any other
bool sleep_action(lua_State* L, std::string& action)
{
    if (lua_type(L, 1) != LUA_TSTRING) {
        fail(L, R"("suspend" or "hibernate" is expected)");
        return false;
    }
    action = lua_tostring(L, 1);
    if (action != "suspend" && action != "hibernate") {
        fail(L, R"("suspend" or "hibernate" is expected)");
        return false;
    }
    return true;
}

int can_sleep_impl(lua_State* L)
{
    std::string action;
    if (!sleep_action(L, action)) {
        return -1;
    }
    const HostState& host = *self(L).host;
    lua_pushboolean(L,
                    host.services.can_sleep && host.services.can_sleep(action));
    return 1;
}

int l_can_sleep(lua_State* L)
{
    return finish(L, can_sleep_impl(L));
}

int sleep_impl(lua_State* L)
{
    std::string action;
    if (!sleep_action(L, action)) {
        return -1;
    }
    const HostState& host = *self(L).host;
    lua_pushboolean(L, host.services.sleep && host.services.sleep(action));
    return 1;
}

int l_sleep(lua_State* L)
{
    return finish(L, sleep_impl(L));
}

// ---- tiny.json ----

// the depth of the value is limited by the parser (json_max_depth)
// NOLINTNEXTLINE(misc-no-recursion)
void push_json(lua_State* L, const Json& value)
{
    luaL_checkstack(L, 4, "the JSON is too deep");
    switch (value.type) {
        case Json::Type::Null:
            lua_pushlightuserdata(L, nullptr);
            break;
        case Json::Type::Boolean:
            lua_pushboolean(L, value.boolean ? 1 : 0);
            break;
        case Json::Type::Number:
            lua_pushnumber(L, value.number);
            break;
        case Json::Type::String:
            lua_pushlstring(L, value.string.data(), value.string.size());
            break;
        case Json::Type::Array: {
            lua_createtable(L, static_cast<int>(value.array.size()), 0);
            lua_Integer index = 1;
            for (const Json& item : value.array) {
                push_json(L, item);
                lua_rawseti(L, -2, index++);
            }
            break;
        }
        case Json::Type::Object:
            lua_createtable(L, 0, static_cast<int>(value.object.size()));
            for (const auto& [key, item] : value.object) {
                push_json(L, item);
                lua_setfield(L, -2, key.c_str());
            }
            break;
    }
}

int l_json_decode(lua_State* L)
{
    size_t length = 0;
    const char* text = luaL_checklstring(L, 1, &length);
    std::string error;
    const auto value = parse_json(std::string(text, length), &error);
    if (!value) {
        lua_pushnil(L);
        lua_pushlstring(L, error.data(), error.size());
        return 2;
    }
    push_json(L, *value);
    return 1;
}

// ---- require ----

//! `require("name")` loads `name.lua` of the directory of the plugin
int require_impl(lua_State* L)
{
    Plugin& plugin = self(L);
    if (lua_type(L, 1) != LUA_TSTRING) {
        return fail(L, "the name of a module is a string");
    }
    const std::string name = lua_tostring(L, 1);
    const auto word = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9') || c == '_';
    };
    const bool good = !name.empty() && name.front() != '.' &&
                      name.back() != '.' &&
                      name.find("..") == std::string::npos &&
                      std::all_of(name.begin(), name.end(),
                                  [&](char c) { return word(c) || c == '.'; });
    if (!good) {
        lua_pushfstring(L,
                        "the name of a module has letters, digits, _ and "
                        "dots: %s",
                        name.c_str());
        return -1;
    }
    lua_getfield(L, LUA_REGISTRYINDEX, "tiny.loaded");
    lua_getfield(L, -1, name.c_str());
    if (!lua_isnil(L, -1)) {
        return 1;
    }
    lua_pop(L, 1);
    if (!plugin.loading.insert(name).second) {
        lua_pushfstring(L, "the module %s requires itself", name.c_str());
        return -1;
    }
    std::string file = name;
    std::replace(file.begin(), file.end(), '.', '/');
    const std::string path = plugin.info.dir + "/" + file + ".lua";
    if (luaL_loadfile(L, path.c_str()) != LUA_OK) {
        plugin.loading.erase(name);
        return -1; // the message of Lua is on the stack
    }
    lua_pushstring(L, name.c_str());
    const int status = lua_pcall(L, 1, 1, 0);
    plugin.loading.erase(name); // also after an error, which goes on
    if (status != LUA_OK) {
        return -1;
    }
    if (lua_isnil(L, -1)) { // a module that returns nothing is `true`
        lua_pop(L, 1);
        lua_pushboolean(L, 1);
    }
    lua_pushvalue(L, -1);
    lua_setfield(L, -3, name.c_str());
    return 1;
}

int l_require(lua_State* L)
{
    return finish(L, require_impl(L));
}

// ---- the state of a plugin ----

void register_class(lua_State* L, const char* name, const luaL_Reg* methods)
{
    luaL_newmetatable(L, name);
    lua_newtable(L);
    luaL_setfuncs(L, methods, 0);
    lua_setfield(L, -2, "__index");
    lua_pop(L, 1);
}

void remove_function(lua_State* L, const char* table, const char* name)
{
    if (table == nullptr) {
        lua_pushnil(L);
        lua_setglobal(L, name);
        return;
    }
    lua_getglobal(L, table);
    lua_pushnil(L);
    lua_setfield(L, -2, name);
    lua_pop(L, 1);
}

void open_libraries(lua_State* L)
{
    // "_G" and not LUA_GNAME: Lua 5.3 does not have the macro
    const luaL_Reg libraries[] = {{"_G", luaopen_base},
                                  {LUA_TABLIBNAME, luaopen_table},
                                  {LUA_STRLIBNAME, luaopen_string},
                                  {LUA_MATHLIBNAME, luaopen_math},
                                  {LUA_UTF8LIBNAME, luaopen_utf8},
                                  {LUA_COLIBNAME, luaopen_coroutine},
                                  {LUA_OSLIBNAME, luaopen_os},
                                  {nullptr, nullptr}};
    for (const luaL_Reg* lib = libraries; lib->func != nullptr; ++lib) {
        luaL_requiref(L, lib->name, lib->func, 1);
        lua_pop(L, 1);
    }
    // the plugin does what it needs through `tiny`
    remove_function(L, nullptr, "dofile");
    remove_function(L, nullptr, "loadfile");
    for (const char* name :
         {"execute", "remove", "rename", "tmpname", "exit", "setlocale"}) {
        remove_function(L, "os", name);
    }
}

const luaL_Reg tiny_functions[] = {{"log", l_log},
                                   {"setting", l_setting},
                                   {"config", l_config},
                                   {"theme", l_theme},
                                   {"set_theme", l_set_theme},
                                   {"theme_mode", l_theme_mode},
                                   {"has_icon", l_has_icon},
                                   {"on_config", l_on_config},
                                   {"on_key", l_on_key},
                                   {"after", l_after},
                                   {"every", l_every},
                                   {"exec", l_exec},
                                   {"watch", l_watch},
                                   {"launch", l_launch},
                                   {"read_file", l_read_file},
                                   {"list_dir", l_list_dir},
                                   {"which", l_which},
                                   {"osd", l_osd},
                                   {"can_sleep", l_can_sleep},
                                   {"sleep", l_sleep},
                                   {nullptr, nullptr}};

const luaL_Reg timer_methods[] = {{"cancel", l_timer_cancel},
                                  {nullptr, nullptr}};

const luaL_Reg watch_methods[] = {{"stop", l_watch_stop}, {nullptr, nullptr}};

const luaL_Reg dock_methods[] = {{"set", l_dock_set},
                                 {"on_click", l_dock_on_click},
                                 {"destroy", l_dock_destroy},
                                 {nullptr, nullptr}};

const luaL_Reg widget_methods[] = {{"set_text", l_widget_set_text},
                                   {"text", l_widget_get_text},
                                   {"set_visible", l_widget_set_visible},
                                   {"on_click", l_widget_on_click},
                                   {"on_scroll", l_widget_on_scroll},
                                   {"set_icon", l_widget_set_icon},
                                   {"popup", l_widget_popup},
                                   {"close_popup", l_widget_close_popup},
                                   {"popup_open", l_widget_popup_open},
                                   {"destroy", l_widget_destroy},
                                   {nullptr, nullptr}};

void set_text_field(lua_State* L, const char* name, const std::string& value)
{
    lua_pushlstring(L, value.data(), value.size());
    lua_setfield(L, -2, name);
}

//! The global `tiny`
void make_module(Plugin& plugin)
{
    lua_State* L = plugin.L;
    lua_pushlightuserdata(L, &plugin);
    lua_rawsetp(L, LUA_REGISTRYINDEX, &plugin_key);
    lua_newtable(L);
    lua_setfield(L, LUA_REGISTRYINDEX, "tiny.loaded");
    register_class(L, widget_meta, widget_methods);
    register_class(L, dock_meta, dock_methods);
    register_class(L, timer_meta, timer_methods);
    register_class(L, watch_meta, watch_methods);

    luaL_newlib(L, tiny_functions);
    lua_pushinteger(L, api_level);
    lua_setfield(L, -2, "api");
    set_text_field(L, "version", plugin.host->services.version);
    set_text_field(L, "platform", platform_name);

    lua_createtable(L, 0, 4);
    set_text_field(L, "id", plugin.info.id);
    set_text_field(L, "name", plugin.info.name);
    set_text_field(L, "version", plugin.info.version);
    set_text_field(L, "dir", plugin.info.dir);
    lua_setfield(L, -2, "plugin");

    lua_createtable(L, 0, 2);
    lua_pushcfunction(L, l_label);
    lua_setfield(L, -2, "label");
    lua_pushcfunction(L, l_button);
    lua_setfield(L, -2, "button");
    lua_setfield(L, -2, "panel");

    lua_createtable(L, 0, 1);
    lua_pushcfunction(L, l_dock_button);
    lua_setfield(L, -2, "button");
    lua_setfield(L, -2, "dock");

    lua_createtable(L, 0, 2);
    lua_pushcfunction(L, l_json_decode);
    lua_setfield(L, -2, "decode");
    lua_pushlightuserdata(L, nullptr);
    lua_setfield(L, -2, "null");
    lua_setfield(L, -2, "json");

    lua_setglobal(L, "tiny");
    lua_pushcfunction(L, l_log);
    lua_setglobal(L, "print");
    lua_pushcfunction(L, l_require);
    lua_setglobal(L, "require");
}

//! The plugin that runs with the id, or null
Plugin* find_running(const HostState& host, const std::string& id)
{
    for (const auto& plugin : host.running) {
        if (plugin->info.id == id) {
            return plugin.get();
        }
    }
    return nullptr;
}

//! Free what a plugin holds; the plugin is not used after it
void shutdown(Plugin& plugin)
{
    // the programs first: nothing may call into a state that is closing
    plugin.runner.reset();
    plugin.dbus.reset(); // before the state: it frees the functions in it
    Timers& timers = *plugin.host->services.timers;
    for (const auto& [id, ref] : plugin.timers) {
        timers.cancel(id);
    }
    plugin.timers.clear();
    while (!plugin.keys.empty()) {
        release_key(plugin, plugin.keys.begin()->first);
    }
    for (const auto& entry : plugin.entries) {
        if (entry->widget != nullptr) {
            plugin.host->services.panel->remove(entry->widget.get());
        }
    }
    plugin.entries.clear();
    for (const auto& entry : plugin.dock_entries) {
        if (entry->id != 0) {
            plugin.host->services.dock->remove_extra(entry->id);
        }
    }
    plugin.dock_entries.clear();
    plugin.graveyard.clear();
    if (plugin.L != nullptr) {
        lua_close(plugin.L);
        plugin.L = nullptr;
    }
}

//! Start a plugin: its own state, the module `tiny` and `plugin.lua`
std::unique_ptr<Plugin> start(HostState& host, const PluginInfo& info, int rank,
                              std::string& error)
{
    auto plugin = std::make_unique<Plugin>();
    plugin->host = &host;
    plugin->info = info;
    plugin->rank = rank;
    const auto config = host.config.plugins.find(info.id);
    if (config != host.config.plugins.end()) {
        plugin->values = config->second.values;
    }
    plugin->runner = std::make_unique<Runner>(*host.services.timers,
                                              *host.services.watches);
    plugin->L = luaL_newstate();
    if (plugin->L == nullptr) {
        error = "out of memory";
        return nullptr;
    }
    open_libraries(plugin->L);
    make_module(*plugin);
    {
        Plugin* const p = plugin.get();
        HostState* const state = &host;
        DbusBinding::Services bus_services;
        bus_services.timers = host.services.timers;
        bus_services.call = [p](int ref, int nargs) {
            return call_ref(*p, ref, nargs);
        };
        bus_services.bus = [state](dbus::BusType type, std::string& reason) {
            return shared_bus(*state, type, reason);
        };
        bus_services.retire = [state](std::shared_ptr<dbus::Bus> bus) {
            retire_bus(*state, std::move(bus));
        };
        plugin->dbus = std::make_unique<DbusBinding>(plugin->L,
                                                     std::move(bus_services));
    }
    lua_sethook(plugin->L, time_hook, LUA_MASKCOUNT, hook_every);

    const std::string main = info.dir + "/plugin.lua";
    if (luaL_loadfile(plugin->L, main.c_str()) != LUA_OK) {
        error = lua_tostring(plugin->L, -1);
        shutdown(*plugin);
        return nullptr;
    }
    // the same call as of the other functions, but the error is kept
    lua_State* L = plugin->L;
    lua_pushcfunction(L, traceback);
    lua_insert(L, -2);
    plugin->depth = 1;
    plugin->call_start = std::chrono::steady_clock::now();
    const int status = lua_pcall(L, 0, 0, -2);
    plugin->depth = 0;
    if (status != LUA_OK) {
        error = lua_tostring(L, -1);
        shutdown(*plugin);
        return nullptr;
    }
    lua_pop(L, 1); // the function of the traceback
    return plugin;
}

} // namespace

struct PluginHost::Impl {
    HostState state;
};

PluginHost::PluginHost(HostServices services): impl(std::make_unique<Impl>())
{
    impl->state.services = std::move(services);
}

PluginHost::~PluginHost()
{
    stop();
    HostState& host = impl->state;
    if (host.retire_timer != 0) {
        host.services.timers->cancel(host.retire_timer);
    }
    host.retired.clear();
}

void PluginHost::stop()
{
    HostState& host = impl->state;
    // the last started goes first
    while (!host.running.empty()) {
        shutdown(*host.running.back());
        host.running.pop_back();
    }
    for (auto& bus : host.buses) { // made again when a plugin asks
        if (bus) {
            retire_bus(host, std::move(bus));
        }
    }
    if (host.services.hide_osd) { // it showed what a plugin said
        host.services.hide_osd();
    }
}

std::vector<std::string> PluginHost::running() const
{
    std::vector<std::string> ids;
    for (const auto& plugin : impl->state.running) {
        ids.push_back(plugin->info.id);
    }
    return ids;
}

std::string PluginHost::error_of(const std::string& id) const
{
    const auto it = impl->state.errors.find(id);
    return it == impl->state.errors.end() ? "" : it->second;
}

bool PluginHost::apply(const std::vector<PluginInfo>& found,
                       const wm::Config& config)
{
    HostState& host = impl->state;
    std::vector<const PluginInfo*> infos;
    for (const PluginInfo& info : found) {
        if (plugin_enabled(info, config)) {
            infos.push_back(&info);
        }
    }
    // the place in this order is the place in the panel
    std::sort(infos.begin(), infos.end(),
              [&config](const PluginInfo* a, const PluginInfo* b) {
                  return nearer_to_edge(a->id, b->id, config.panel_order);
              });
    std::vector<HostState::Attempt> wanted;
    for (const PluginInfo* info : infos) {
        HostState::Attempt attempt{info->id, info->dir, info->version, {}};
        const auto it = config.plugins.find(info->id);
        if (it != config.plugins.end()) {
            attempt.values = it->second.values;
        }
        wanted.push_back(std::move(attempt));
    }

    const auto same_plugin = [](const HostState::Attempt& a,
                                const HostState::Attempt& b) {
        return a.id == b.id && a.dir == b.dir && a.version == b.version;
    };
    bool restart = wanted.size() != host.attempts.size() ||
                   !std::equal(wanted.begin(), wanted.end(),
                               host.attempts.begin(), same_plugin);
    const bool changed = host.config.raw != config.raw;
    std::vector<std::string> to_tell; //!< ids of the plugins to tell
    if (!restart) {
        for (size_t i = 0; i < wanted.size(); ++i) {
            const Plugin* const running = find_running(host, wanted[i].id);
            if (wanted[i].values != host.attempts[i].values) {
                // one that can't follow the change starts again; so does one
                // that failed, the user may have mended what was wrong
                if (running == nullptr || running->config_ref == LUA_NOREF) {
                    restart = true;
                } else {
                    to_tell.push_back(wanted[i].id);
                }
            } else if (changed && running != nullptr &&
                       running->config_ref != LUA_NOREF) {
                to_tell.push_back(wanted[i].id);
            }
        }
    }

    host.config = config;
    if (restart) {
        stop();
        host.errors.clear();
        host.attempts = wanted;
        if (host.services.panel == nullptr ||
            !host.services.panel->get_realized()) {
            if (!wanted.empty() && !host.told_no_panel) {
                host.told_no_panel = true;
                log_line(host, "tiny-shell: no panel, the plugins do not run");
            }
            return true;
        }
        for (size_t rank = 0; rank < infos.size(); ++rank) {
            const PluginInfo* const info = infos[rank];
            std::string error;
            auto plugin = start(host, *info, static_cast<int>(rank), error);
            if (plugin) {
                host.running.push_back(std::move(plugin));
            } else {
                host.errors[info->id] = error;
                log_line(host, "tiny-shell: plugin " + info->id +
                                       " did not start: " + error);
            }
        }
        return true;
    }
    host.attempts = wanted;
    for (const std::string& id : to_tell) {
        Plugin* const plugin = find_running(host, id);
        const auto it = config.plugins.find(id);
        plugin->values = it == config.plugins.end()
                                 ? std::map<std::string, std::string>{}
                                 : it->second.values;
        call_ref(*plugin, plugin->config_ref);
    }
    return false;
}

} // namespace tiny::plugin

#endif // TINY_HAVE_LUA
