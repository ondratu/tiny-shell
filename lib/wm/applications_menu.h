#pragma once

#include <X11/extensions/Xrender.h>

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "container.h"
#include "list_box.h"
#include "wm/symbolic_icons.h"
#include "xdg/application_groups.h"
#include "xdg/application_index.h"

namespace tiny::wm {

class DockLine;

//! A list of the menu of the applications: it has the colors of the panel
class MenuList : public tiny::ListBox {
  public:
    //! `icon` is the size of the icons of the rows, 0 for none
    explicit MenuList(int icon);

    void set_events(long mask = 0) override;

    //! The pointer moved over the list
    tiny::Signal on_pointer;

    const tiny::Style& get_style() const override;

    //! Resize it, and count the rows that fit at once (not when the server
    //! tells the new size)
    void set_size(int width, int height);
};

/**
 * @short The menu of the applications in the panel: the groups of the
 * applications at the left, the applications of the selected group at the
 * right.
 *
 * The groups are the ones of `xdg::group_applications()`, the favorites
 * first. The pointer over a group shows its applications, a click on an
 * application starts it (`on_launch`) and closes the menu. Both lists scroll
 * by the wheel. The keyboard: Up and Down move in a list, Right and Left (and
 * Tab) go to the applications and back, Return starts the application (in
 * the groups it goes to the applications), Escape closes the menu.
 *
 * The content is read from the owner every time the menu opens. The menu is
 * as wide as the longest names (at most a third of the screen) and as high as
 * the biggest of the groups and their count (at most two thirds of the screen
 * under the panel); see `set_screen()`.
 */
class ApplicationsMenu : public tiny::Popover {
  public:
    //! An icon that the owner keeps; `picture` is None for none
    struct Icon {
        Picture picture = None;
        int width = 0;
        int height = 0;
    };

    ApplicationsMenu();

    ~ApplicationsMenu() override;

    void realize(::Window parent, int x = 0, int y = 0) override;

    void set_events(long mask = 0) override;

    //! Reads the applications again, selects the first group
    void map_all() override;

    //! The monitor the menu opens on, it limits the size; empty is the root
    void set_screen(const tiny::Rect& monitor) { screen = monitor; }

    //! The icons for an application without an icon; they must live longer
    void set_icons(SymbolicIcons* icons_arg) { symbols = icons_arg; }

    //! The installed applications, sorted by name; they must not change while
    //! the menu is open
    std::function<const std::vector<xdg::Application>&()> list_applications;

    //! The desktop file ids of the favorites
    std::function<std::vector<std::string>()> list_favorites;

    //! An icon of the icon theme by its name (`Icon` of an application),
    //! `shell_theme.menu_icon` big
    std::function<Icon(const std::string&)> named_icon;

    //! Start the application with the desktop file id
    std::function<void(const std::string&)> on_launch;

    const std::vector<xdg::ApplicationGroup>& get_groups() const
    {
        return groups;
    }

    //! Are the keys in the list of the applications (not of the groups)? The
    //! selected application is shown only then.
    bool in_applications() const { return keys_in_apps; }

    //! What a key does (the KeySym of a KeyPress)
    void press(unsigned long keysym);

    MenuList group_list{0};
    MenuList app_list;

  private:
    void refresh();
    void show_group(size_t group);
    void launch_selected();
    //! The width of a text in the font of the lists
    int text_width(const std::string& text) const;
    //! The row of an application; without an icon it gets the generic one
    tiny::ListBox::Item item_of(const xdg::Application& app);
    //! The keys go to the applications (when there are some) or the groups
    void keys_to_apps(bool to_apps);
    tiny::Rect screen_area() const;

    std::unique_ptr<DockLine> line;
    std::vector<xdg::ApplicationGroup> groups;
    const std::vector<xdg::Application>* apps = nullptr;
    SymbolicIcons* symbols = nullptr;
    tiny::Rect screen = {0, 0, 0, 0};
    size_t shown_group = 0;
    bool keys_in_apps = false;
};

} // namespace tiny::wm
