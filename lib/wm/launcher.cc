#include <X11/keysym.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <optional>

#include "wm/shell_theme.h"
#include "image/image.h"
#include "image/pixmap.h"
#include "wm/launcher.h"
#include "x_util.h"
#include "xdg/application_launch.h"
#include "xdg/application_search.h"

namespace tiny::wm {

namespace {

constexpr size_t recent_count = 16;

void fit(tiny::Widget& widget, const tiny::Rect& r)
{
    widget.resize(r.width, r.height);
    if (widget.get_realized()) {
        XMoveWindow(tiny::get_display(), widget.get_window(), r.x, r.y);
    }
}

// The language of the names in the desktop files
std::string message_locale()
{
    for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
        const char* value = getenv(name);
        if (value != nullptr && *value != '\0') {
            return value;
        }
    }
    return "";
}

} // namespace

Launcher::Launcher():
    tiny::Popover(1, 1),
    entry(1, shell_theme.win_header),
    grid(1, 1, 1, 1, 1, shell_theme.launcher_dot),
    prev_page(1, 1, "<"),
    next_page(1, 1, ">")
{
    name = "launcher";
    set_style_override(&shell_theme.launcher_widgets);
    entry.pass_horizontal_keys(); // Left and Right move in the grid
    entry.on_change.connect([this](tiny::Object* o, const XEvent& e, void* d) {
        search(o, e, d);
    });
    entry.on_activate.connect([this](tiny::Object* o, const XEvent& e,
                                     void* d) { run(o, e, d); });
    entry.on_cancel.connect([this](tiny::Object* o, const XEvent& e, void* d) {
        close(o, e, d);
    });
    entry.on_key.connect([this](tiny::Object* o, const XEvent& e, void* d) {
        move(o, e, d);
    });
    grid.on_activate.connect([this](tiny::Object* o, const XEvent& e, void* d) {
        run(o, e, d);
    });
    grid.on_context.connect([this](tiny::Object*, const XEvent& e, void*) {
        if (on_menu && grid.get_selected() < found.size()) {
            on_menu(index.applications()[found[grid.get_selected()]].id,
                    e.xbutton);
        }
    });
    prev_page.on_click.connect([this](tiny::Object* o, const XEvent& e,
                                      void* d) { turn(o, e, d); });
    next_page.on_click.connect([this](tiny::Object* o, const XEvent& e,
                                      void* d) { turn(o, e, d); });
}

Launcher::~Launcher()
{
    free_icons();
    free_icons(display, window_icons);
    free_icons(display, sized_icons);
    free_icons(display, named_icons);
}

void Launcher::realize(::Window root, int, int)
{
    root_window = root;
    relayout(); // the sizes are known before the windows are created

    tiny::Popover::realize(root, 0, 0);
    XSetWindowBorderWidth(display, window, 0);

    add(&entry, layout.entry.x, layout.entry.y);
    add(&grid, layout.grid.x, layout.grid.y);
    add(&prev_page, layout.prev.x, layout.prev.y);
    add(&next_page, layout.next.x, layout.next.y);
}

// The screen can change its size while the launcher is hidden
void Launcher::relayout()
{
    tiny::Rect on = screen;
    if (on.width <= 0 || on.height <= 0) {
        XWindowAttributes attrs;
        if (XGetWindowAttributes(display, root_window, &attrs) == 0) {
            return;
        }
        on = {0, 0, attrs.width, attrs.height};
    }
    placed = on;
    const LauncherLayout next =
            LauncherLayout::compute(on.width, on.height, shell_theme);
    if (next.icon != layout.icon) {
        free_icons(); // loaded in the other size
    }
    arrange(next);
}

void Launcher::arrange(const LauncherLayout& next)
{
    layout = next;
    width = layout.screen.width;
    height = layout.screen.height;
    if (is_realized) {
        XMoveResizeWindow(display, window, placed.x, placed.y,
                          tiny::x_dim(width), tiny::x_dim(height));
    }
    fit(entry, layout.entry);
    if (grid.get_realized()) {
        XMoveWindow(display, grid.get_window(), layout.grid.x, layout.grid.y);
    }
    // the size and the redraw, after the grid is in its place
    grid.set_geometry(layout.columns, layout.rows, layout.cell_width,
                      layout.cell_height, layout.icon);
    fit(prev_page, layout.prev);
    fit(next_page, layout.next);
}

// The buttons of the pages are mapped only when there are pages
void Launcher::map_all()
{
    map();
    entry.map_all();
    grid.map_all();
    update_buttons();
}

void Launcher::update_buttons()
{
    if (!is_maped) {
        return;
    }
    if (grid.page_count() > 1) {
        prev_page.map();
        next_page.map();
    } else {
        prev_page.unmap();
        next_page.unmap();
    }
}

void Launcher::free_icons()
{
    free_icons(display, icons);
}

void Launcher::free_icons(::Display* x_display,
                          std::map<std::string, Icon>& list)
{
    for (auto& [id, icon] : list) {
        if (icon.picture != None) {
            XRenderFreePicture(x_display, icon.picture);
        }
        if (icon.pixmap != None) {
            XFreePixmap(x_display, icon.pixmap);
        }
    }
    list.clear();
}

void Launcher::set_screen(const tiny::Rect& monitor)
{
    screen = monitor;
    if (is_realized && !is_maped) {
        relayout();
    }
}

void Launcher::popup()
{
    relayout();
    load();
    find();
    map_all();
    XRaiseWindow(display, window);
    for (const tiny::Widget* widget : above) {
        XRaiseWindow(display, widget->get_window());
    }
    entry.set_focus();
}

void Launcher::toggle()
{
    if (is_maped) {
        close(this, XEvent(), nullptr);
    } else {
        popup();
    }
}

void Launcher::hide()
{
    if (is_maped) {
        close(this, XEvent(), nullptr);
    }
}

void Launcher::refocus()
{
    if (is_maped) {
        entry.set_focus();
    }
}

void Launcher::close(Object*, const XEvent&, void*)
{
    entry.clear();
    unmap();
}

void Launcher::search(Object*, const XEvent&, void*)
{
    find();
}

void Launcher::move(Object*, const XEvent& e, void*)
{
    switch (XLookupKeysym(const_cast<XKeyEvent*>(&e.xkey), 0)) {
        case XK_Left:
            grid.select_prev();
            break;
        case XK_Right:
            grid.select_next();
            break;
        case XK_Up:
            grid.select_up();
            break;
        case XK_Down:
            grid.select_down();
            break;
        case XK_Page_Up:
            grid.select_page(false);
            break;
        case XK_Page_Down:
            grid.select_page(true);
            break;
        default:
            break;
    }
}

void Launcher::run(Object* o, const XEvent& e, void* data)
{
    if (found.empty()) {
        return;
    }
    const xdg::Application& app =
            index.applications()[found[grid.get_selected()]];
    if (start(app)) {
        close(o, e, data);
    } // else keep the launcher and the text, so the user can try again
}

bool Launcher::start(const xdg::Application& app, std::string_view exec)
{
    std::string startup_id;
    if (app.entry.startup_notify && begin_startup) {
        startup_id = begin_startup(app);
    }
    if (xdg::launch(app, {}, terminal, exec, startup_id) < 0) {
        const int error = errno;
        if (!startup_id.empty() && cancel_startup) {
            cancel_startup(startup_id);
        }
        auto argv = xdg::expand_exec(app, {}, exec);
        if (app.entry.terminal && !terminal.empty()) {
            argv = terminal; // the program that did not start
        }
        tiny::error("Can't start %s (%s): %s", app.entry.name.c_str(),
                    argv.empty() ? "no command" : argv[0].c_str(),
                    strerror(error));
        return false;
    }
    remember(app.id);
    return true;
}

bool Launcher::launch(const std::string& id)
{
    const xdg::Application* app = find_application(id);
    return app != nullptr && start(*app);
}

std::vector<std::string> Launcher::action_names(const std::string& id)
{
    std::vector<std::string> names;
    if (const xdg::Application* app = find_application(id)) {
        for (const xdg::DesktopAction& action : app->entry.actions) {
            names.push_back(action.name);
        }
    }
    return names;
}

bool Launcher::launch_action(const std::string& id, size_t number)
{
    const xdg::Application* app = find_application(id);
    if (app == nullptr || number >= app->entry.actions.size()) {
        return false;
    }
    return start(*app, app->entry.actions[number].exec);
}

// cppcheck-suppress constParameterPointer ; the signature of a handler
void Launcher::turn(Object* o, const XEvent&, void*)
{
    grid.select_page(o == &next_page);
}

void Launcher::load()
{
    if (loaded) {
        return;
    }
    loaded = true;

    const char* data_home = getenv("XDG_DATA_HOME");
    const char* data_dirs_env = getenv("XDG_DATA_DIRS");
    const char* home = getenv("HOME");
    const std::string with_local =
            xdg::data_dirs_with(data_dirs_env, local_share);
    const char* data_dirs = with_local.empty() ? nullptr : with_local.c_str();
    index.scan(xdg::application_dirs(data_home, data_dirs, home),
               message_locale());
    icon_theme = std::make_unique<xdg::IconTheme>(
            xdg::icon_dirs(data_home, data_dirs, home),
            xdg::pixmap_dirs(data_home, data_dirs, home));
}

void Launcher::find()
{
    found = xdg::search_applications(index.applications(), entry.get_text(),
                                     recent);
    grid.set_items(found.size(), [this](size_t row) { return item_of(row); });
    update_buttons();
}

tiny::IconGrid::Item Launcher::item_of(size_t row)
{
    const xdg::Application& app = index.applications()[found[row]];
    const Icon& icon = icon_of(app);

    tiny::IconGrid::Item item;
    item.text = app.entry.name;
    item.icon = icon.picture;
    item.icon_width = icon.width;
    item.icon_height = icon.height;
    if (icon.picture == None && symbols != nullptr) { // the generic icon
        const SymbolicIcons::Icon& generic = symbols->get(
                "application-x-executable", layout.icon,
                lighter(grid.get_style().get_fg(
                        static_cast<uint8_t>(tiny::Style::State::Normal))));
        item.icon = generic.picture;
        item.icon_width = generic.width;
        item.icon_height = generic.height;
    }
    return item;
}

const Launcher::Icon& Launcher::icon_of(const xdg::Application& app)
{
    auto it = icons.find(app.id);
    if (it == icons.end()) { // also an application with no icon, only once
        it = icons.emplace(app.id, load_icon(app.entry.icon, layout.icon))
                     .first;
    }
    return it->second;
}

const xdg::Application* Launcher::find_application(std::string_view instance,
                                                   std::string_view class_name)
{
    load();
    const auto& apps = index.applications();
    const size_t app =
            xdg::find_application_of_window(apps, instance, class_name);
    return app == apps.size() ? nullptr : &apps[app];
}

const xdg::Application* Launcher::find_application(const std::string& id)
{
    load();
    const auto& apps = index.applications();
    const auto it = std::find_if(
            apps.begin(), apps.end(),
            [&id](const xdg::Application& app) { return app.id == id; });
    return it == apps.end() ? nullptr : &*it;
}

const std::vector<xdg::Application>& Launcher::applications()
{
    load();
    return index.applications();
}

const Launcher::Icon& Launcher::named_icon(const std::string& icon_name,
                                           int size)
{
    load(); // the icon theme
    const std::string key = icon_name + '@' + std::to_string(size);
    auto it = named_icons.find(key);
    if (it == named_icons.end()) {
        it = named_icons.emplace(key, load_icon(icon_name, size)).first;
    }
    return it->second;
}

const Launcher::Icon& Launcher::application_icon(const xdg::Application& app)
{
    auto it = window_icons.find(app.id);
    if (it == window_icons.end()) {
        it = window_icons
                     .emplace(app.id,
                              load_icon(app.entry.icon, shell_theme.icon))
                     .first;
    }
    return it->second;
}

const Launcher::Icon& Launcher::application_icon(const xdg::Application& app,
                                                 int size)
{
    const std::string key = app.id + '@' + std::to_string(size);
    auto it = sized_icons.find(key);
    if (it == sized_icons.end()) {
        it = sized_icons.emplace(key, load_icon(app.entry.icon, size)).first;
    }
    return it->second;
}

const Launcher::Icon& Launcher::application_icon(std::string_view instance,
                                                 std::string_view class_name)
{
    static const Icon no_icon;
    const xdg::Application* app = find_application(instance, class_name);
    return app == nullptr ? no_icon : application_icon(*app);
}

Launcher::Icon Launcher::load_icon(const std::string& icon_name, int size) const
{
    Icon icon;
    if (icon_name.empty() || !icon_theme) {
        return icon;
    }

    const std::string file = icon_theme->find(icon_name, size);
    if (file.empty()) {
        return icon;
    }
    const auto loaded_image = image::load_image(file, size);
    const auto scaled_image = loaded_image
                                      ? image::scale_image(*loaded_image, size)
                                      : std::nullopt;
    if (!scaled_image) {
        return icon;
    }

    icon.pixmap = image::create_pixmap(display, root_window, *scaled_image);
    if (icon.pixmap == None) {
        return icon;
    }
    icon.picture = image::create_argb_picture(display, icon.pixmap);
    icon.width = scaled_image->width;
    icon.height = scaled_image->height;
    return icon;
}

void Launcher::remember(const std::string& id)
{
    recent.erase(std::remove(recent.begin(), recent.end(), id), recent.end());
    recent.insert(recent.begin(), id);
    if (recent.size() > recent_count) {
        recent.resize(recent_count);
    }
}

} // namespace tiny::wm
