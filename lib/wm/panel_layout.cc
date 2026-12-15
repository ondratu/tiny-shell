#include "wm/panel_layout.h"

#include <algorithm>

namespace tiny::wm {

namespace {

//! The groups at the right side, from the edge of the screen
constexpr PanelGroup right_groups[] = {
        PanelGroup::Clock, PanelGroup::Indicators, PanelGroup::Keyboard,
        PanelGroup::Plugins, PanelGroup::Tray};

//! The groups that may be left out, the one that is kept the longest first
constexpr PanelGroup optional_groups[] = {PanelGroup::Tray,
                                          PanelGroup::Plugins};

bool may_be_left_out(PanelGroup group)
{
    return group == PanelGroup::Plugins || group == PanelGroup::Tray;
}

} // namespace

PanelPlaces layout_panel(int width, int left_start,
                         const std::vector<PanelItem>& items,
                         ClockPosition clock, int more_width)
{
    PanelPlaces places;
    places.x.resize(items.size());

    int left = left_start;
    const auto put_left = [&](PanelGroup group) {
        for (size_t i = 0; i < items.size(); ++i) {
            if (items[i].group == group) {
                places.x[i] = left;
                left += items[i].width;
            }
        }
    };
    put_left(PanelGroup::Left);
    if (clock == ClockPosition::Left) {
        put_left(PanelGroup::Clock);
    }

    int clock_width = 0;
    int fixed = 0;    // at the right, always shown
    int optional = 0; // at the right, may be left out
    for (const PanelItem& item : items) {
        if (item.group == PanelGroup::Clock) {
            clock_width += item.width;
            if (clock == ClockPosition::Right) {
                fixed += item.width;
            }
        } else if (may_be_left_out(item.group)) {
            optional += item.width;
        } else if (item.group != PanelGroup::Left) {
            fixed += item.width;
        }
    }

    const int edge = width - 1; // as a box: one pixel before its width
    if (clock == ClockPosition::Center && clock_width > 0) {
        const int needed = fixed + std::min(optional, more_width);
        left = std::max(left, std::min((width - clock_width) / 2,
                                       edge - needed - clock_width));
        put_left(PanelGroup::Clock);
    }

    std::vector<bool> shown(items.size(), true);
    const bool overflow = optional > 0 && fixed + optional > edge - left;
    if (overflow) {
        int room = edge - left - fixed - more_width;
        bool full = false; // nothing is shown after one that did not fit
        for (const PanelGroup group : optional_groups) {
            for (size_t i = 0; i < items.size(); ++i) {
                if (items[i].group != group) {
                    continue;
                }
                full = full || items[i].width > room;
                shown[i] = !full;
                room -= full ? 0 : items[i].width;
            }
        }
    }

    int right = edge;
    for (const PanelGroup group : right_groups) {
        if (group == PanelGroup::Clock && clock != ClockPosition::Right) {
            continue;
        }
        for (size_t i = 0; i < items.size(); ++i) {
            if (items[i].group == group && shown[i]) {
                right -= items[i].width;
                places.x[i] = right;
            }
        }
    }
    // not over the clock or the main menu: a panel that narrow has no button
    if (overflow && right - more_width >= left) {
        places.more_x = right - more_width;
    }
    return places;
}

} // namespace tiny::wm
