#include "wm/notification_dialog.h"

#include <algorithm>
#include <string>

#include "wm/shell_theme.h"

namespace tiny::wm {

namespace {

//! Between the cards and the calendar: the color of the border shows through
constexpr int pane_gap = 2;

std::string quiet_text(bool on)
{
    return on ? "[x] Do Not Disturb" : "[ ] Do Not Disturb";
}

} // namespace

NotificationDialog::NotificationDialog(const CalendarDate& today,
                                       WeekStart start,
                                       std::vector<Notification> notes,
                                       bool with_notifications):
    tiny::Popover(CalendarView::width_of(today, start) +
                          (with_notifications
                                   ? NotificationListView::width() + pane_gap
                                   : 0),
                  /* set by realize() */ 1),
    calendar_view(*this, today, start),
    with_column(with_notifications)
{
    name = "wm_notification_dialog";
    set_style_override(&shell_theme.panel_widgets);
    if (notes.empty() || !with_notifications) {
        return;
    }
    list_view = std::make_unique<NotificationListView>(*this, std::move(notes));
    list_view->on_pick = [this](uint32_t id) {
        unmap();
        if (on_pick) {
            on_pick(id);
        }
    };
    list_view->on_action = [this](uint32_t id, const std::string& key) {
        unmap();
        if (on_action) {
            on_action(id, key);
        }
    };
    list_view->on_close = [this](uint32_t id) {
        if (on_close) {
            on_close(id);
        }
    };
    list_view->on_clear = [this] {
        unmap();
        if (on_clear) {
            on_clear();
        }
    };
    list_view->on_clear_group = [this](const std::vector<uint32_t>& ids) {
        if (on_clear_group) {
            on_clear_group(ids);
        }
    };
    list_view->on_toggle_group = [this](const std::string& key, bool open) {
        if (on_toggle_group) {
            on_toggle_group(key, open);
        }
    };
    list_view->pictures = [this](const Notification& note, int image_side,
                                 int app_side) {
        return pictures ? pictures(note, image_side, app_side)
                        : NotificationPictures{};
    };
}

void NotificationDialog::unmap()
{
    const bool was_open = get_maped();
    tiny::Popover::unmap();
    if (was_open && on_closed) {
        on_closed();
    }
}

NotificationDialog::~NotificationDialog() = default;

void NotificationDialog::realize(::Window parent_arg, int x, int y)
{
    if (is_realized) {
        return;
    }
    tiny::Popover::realize(parent_arg, x, y);
    const int line = shell_theme.popup_item_height;
    const int room_left =
            room > 0 ? room
                     : XDisplayHeight(display, XDefaultScreen(display)) -
                               4 * line;

    // the column of the notifications: the switch, then the cards
    int list_height = 0;
    int calendar_left = 0;
    if (with_column) {
        const int wide = NotificationListView::width();
        quiet_switch = std::make_unique<tiny::LabelButton>(wide, line,
                                                           quiet_text(quiet));
        quiet_switch->on_click.connect([this](const XEvent&) {
            quiet = !quiet;
            quiet_switch->set_text(quiet_text(quiet));
            if (on_quiet) {
                on_quiet(quiet);
            }
        });
        add(quiet_switch.get(), 0, 0);
        // `add` gives the style of the dialog
        quiet_switch->set_style_override(&shell_theme.panel_widgets);
        quiet_switch->set_events();
        list_height = line;
        if (list_view) {
            // the gap between the switch and the cards is the border
            list_height += pane_gap;
            list_height += list_view->build(
                    0, list_height, std::max(0, room_left - list_height));
        }
        calendar_left = wide + pane_gap;
    }
    // the calendar keeps the color of a popup, the gaps between the cards
    // (and between the panes) have the color of the border
    const int calendar_width = calendar_view.width();
    calendar_ground =
            std::make_unique<tiny::Label>(calendar_width, 1); // sized below
    add(calendar_ground.get(), calendar_left, 0);
    const int calendar_height = calendar_view.build(calendar_left, 0);
    const int total = std::max(calendar_height, list_height);
    calendar_ground->resize(calendar_width, total);
    if (with_column && list_height < total) {
        // under the cards the dialog has the color of a popup, not of a gap
        list_ground = std::make_unique<tiny::Label>(
                NotificationListView::width(), total - list_height);
        add(list_ground.get(), 0, list_height);
    }
    resize(width, total);
    height = total; // the server tells it later
    XSetWindowBackground(display, window,
                         get_style().get_br(get_theme_state()));
}

void NotificationDialog::open_under(int middle, int top)
{
    const int screen = XDisplayWidth(display, XDefaultScreen(display));
    const int half = get_width() / 2;
    const int whole = get_width() + 2 * get_border();
    const int left = std::clamp(middle - half, 0, std::max(0, screen - whole));
    popup(left + half, top - get_border()); // popup() centers on x
}

} // namespace tiny::wm
