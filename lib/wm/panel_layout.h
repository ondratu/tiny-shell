#pragma once

#include <optional>
#include <vector>

namespace tiny::wm {

//! `[panel] clock_position`
enum class ClockPosition { Left, Center, Right };

//! `[panel] notifications`: when the count of the notifications is in the
//! panel (the dialog opens from the clock in any case): Shown is always and
//! Hidden is never
enum class NotificationCount { Auto, Shown, Hidden };

/**
 * @short The groups of the widgets of the panel.
 *
 * At the left are the widgets of `Left`, at the right, from the edge of the
 * screen: the clock (when it is there), `Indicators`, `Keyboard`, `Plugins` and
 * `Tray`.
 */
enum class PanelGroup {
    Left,       //!< after the main menu and Applications
    Clock,      //!< where `ClockPosition` says
    Indicators, //!< the status icons: the battery, the volume, the network...
    Keyboard,   //!< the layout of the keyboard
    Plugins,    //!< the other plugins
    Tray        //!< the icons of programs
};

//! A widget to be placed
struct PanelItem {
    PanelGroup group;
    int width;
};

//! Where the widgets are
struct PanelPlaces {
    //! The left edge of each item; nothing when there is no room for it
    std::vector<std::optional<int>> x;
    //! The button of the items that do not fit; nothing when all do
    std::optional<int> more_x;
};

/**
 * @short Place the widgets in a panel.
 *
 * `left_start` is the end of what is always at the left (the main menu). The
 * items of a group are given in their order: at the right side from the edge
 * of the screen, at the left from the left.
 *
 * The clock in the center is exactly in the middle; it moves to the left only
 * when the widgets that are always shown (and the button) need the room.
 * When the right side is full, the last of the `Plugins` are left out first,
 * then the last of the `Tray`; a button of `more_width` stands for them,
 * unless there is no room even for it.
 */
PanelPlaces layout_panel(int width, int left_start,
                         const std::vector<PanelItem>& items,
                         ClockPosition clock, int more_width);

} // namespace tiny::wm
