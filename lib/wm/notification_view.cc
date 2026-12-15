#include "wm/notification_view.h"

#include <algorithm>

#include "wm/notification_center.h"
#include "wm/shell_theme.h"
#include "x_util.h"

namespace tiny::wm {

namespace {

//! The width of a card, in lines of a menu
constexpr int card_lines_wide = 13;
constexpr int list_lines_wide = 16;
//! Between two cards: the color of the border shows through
constexpr int card_gap = 2;

int card_width()
{
    return shell_theme.popup_item_height * card_lines_wide;
}

//! The text that fits `width` pixels in the font of the panel widgets
std::string fitted(::Display* display, const std::string& text, int width)
{
    XftFont* font = shell_theme.panel_widgets.get_font();
    return font == nullptr ? text : tiny::fit_text(display, font, text, width);
}

//! A button of a card: no border, its text at the left
std::unique_ptr<tiny::LabelButton> make_line(int width, const std::string& text)
{
    auto line = std::make_unique<tiny::LabelButton>(
            width, shell_theme.popup_item_height, text);
    line->set_border(0);
    line->set_text_padding(shell_theme.menu_padding);
    line->set_style_override(&shell_theme.panel_widgets);
    return line;
}

} // namespace

std::string first_line(const std::string& text)
{
    const size_t end = text.find('\n');
    const std::string line = text.substr(0, end);
    const size_t first = line.find_first_not_of(" \t");
    if (first == std::string::npos) {
        return {};
    }
    return line.substr(first, line.find_last_not_of(" \t") - first + 1);
}

std::string notification_line(const Notification& note)
{
    const std::string body = first_line(note.body);
    if (note.summary.empty()) {
        return body.empty() ? note.app_name : body;
    }
    return body.empty() ? note.summary : note.summary + " \xE2\x80\x94 " + body;
}

NotificationToasts::NotificationToasts():
    tiny::Container(1, 1, "wm_notification_toasts")
{
    set_style_override(&shell_theme.panel_widgets);
}

NotificationToasts::~NotificationToasts() = default;

void NotificationToasts::realize(::Window root, int x, int y)
{
    Container::realize(root, x, y);
    // not a window of a program: the manager leaves it alone
    XSetWindowAttributes attrs;
    attrs.override_redirect = True;
    XChangeWindowAttributes(display, window, CWOverrideRedirect, &attrs);
}

void NotificationToasts::clear()
{
    for (const Card& card : cards) {
        remove(card.summary.get());
        if (card.body) {
            remove(card.body.get());
        }
        for (const auto& button : card.buttons) {
            remove(button.get());
        }
    }
    cards.clear();
    ids.clear();
}

void NotificationToasts::update(const NotificationStore& store,
                                const tiny::Rect& area)
{
    if (!is_realized) {
        return error("tiny::wm::NotificationToasts must be realized");
    }
    clear();
    const int line = shell_theme.popup_item_height;
    const int pad = shell_theme.menu_padding;
    const int wide = card_width();
    int top = 0;
    const auto& entries = store.entries();
    for (auto it = entries.rbegin();
         it != entries.rend() && cards.size() < max_shown; ++it) {
        if (!it->popup) {
            continue;
        }
        const Notification& note = it->notification;
        const uint32_t id = note.id;
        Card card;
        card.id = id;
        const int inner = wide - 2 * pad;
        const std::string title =
                note.summary.empty() ? note.app_name : note.summary;
        card.summary = make_line(wide, fitted(display, title, inner));
        card.summary->on_click.connect([this, id](const XEvent&) {
            if (on_pick) {
                on_pick(id);
            }
        });
        const std::string body = first_line(note.body);
        if (!body.empty()) {
            card.body = make_line(wide, fitted(display, body, inner));
            card.body->on_click.connect([this, id](const XEvent&) {
                if (on_pick) {
                    on_pick(id);
                }
            });
        }
        std::vector<const NotificationAction*> actions;
        for (const NotificationAction& action : note.actions) {
            if (action.key != NotificationCenter::default_action) {
                actions.push_back(&action);
            }
        }
        add(card.summary.get(), 0, top);
        card.summary->set_events();
        top += line;
        if (card.body) {
            add(card.body.get(), 0, top);
            card.body->set_events();
            top += line;
        }
        if (!actions.empty()) {
            const int each = wide / static_cast<int>(actions.size());
            int left = 0;
            for (const NotificationAction* action : actions) {
                auto button = std::make_unique<tiny::LabelButton>(
                        each, line,
                        fitted(display,
                               action->label.empty() ? action->key
                                                     : action->label,
                               each - 2 * pad));
                button->set_style_override(&shell_theme.panel_widgets);
                const std::string key = action->key;
                button->on_click.connect([this, id, key](const XEvent&) {
                    if (on_action) {
                        on_action(id, key);
                    }
                });
                add(button.get(), left, top);
                button->set_events();
                card.buttons.push_back(std::move(button));
                left += each;
            }
            top += line;
        }
        top += card_gap;
        ids.push_back(id);
        cards.push_back(std::move(card));
    }
    if (cards.empty()) {
        unmap();
        return;
    }
    top -= card_gap;
    const int margin = pad;
    const int left = std::max(area.x, area.x + area.width - wide - margin);
    XMoveResizeWindow(display, window, left, area.y + margin, tiny::x_dim(wide),
                      tiny::x_dim(top));
    width = wide; // the server tells it later
    height = top;
    placement = {left, area.y + margin, wide, top};
    map_all();
    // the gaps between the cards are the color of the border
    XSetWindowBackground(display, window,
                         get_style().get_br(get_theme_state()));
    XClearWindow(display, window);
    XRaiseWindow(display, window);
}

void NotificationToasts::raise()
{
    if (is_maped) {
        XRaiseWindow(display, window);
    }
}

std::vector<std::string> NotificationToasts::action_texts() const
{
    std::vector<std::string> rv;
    for (const Card& card : cards) {
        for (const auto& button : card.buttons) {
            rv.push_back(button->get_text());
        }
    }
    return rv;
}

std::vector<NotificationList::Line>
NotificationList::lines_of(const NotificationStore& store)
{
    std::vector<Line> rv;
    const auto& entries = store.entries();
    for (auto it = entries.rbegin();
         it != entries.rend() && rv.size() < max_lines; ++it) {
        rv.push_back(
                {it->notification.id, notification_line(it->notification)});
    }
    return rv;
}

NotificationList::NotificationList(std::vector<Line> lines_arg):
    tiny::Popover(shell_theme.popup_item_height * list_lines_wide, 1),
    lines(std::move(lines_arg))
{
    name = "wm_notification_list";
    set_style_override(&shell_theme.panel_widgets);
}

NotificationList::~NotificationList() = default;

void NotificationList::realize(::Window parent_arg, int x, int y)
{
    if (is_realized) {
        return;
    }
    tiny::Popover::realize(parent_arg, x, y);
    const int line = shell_theme.popup_item_height;
    const int inner = width;
    int top = 0;
    for (const Line& item : lines) {
        auto button =
                make_line(inner, fitted(display, item.text,
                                        inner - 2 * shell_theme.menu_padding));
        const uint32_t id = item.id;
        button->on_click.connect([this, id](const XEvent&) {
            unmap();
            if (on_pick) {
                on_pick(id);
            }
        });
        add(button.get(), 0, top);
        buttons.push_back(std::move(button));
        top += line;
    }
    auto clear = make_line(inner, "Dismiss all");
    clear->on_click.connect([this](const XEvent&) {
        unmap();
        if (on_clear) {
            on_clear();
        }
    });
    add(clear.get(), 0, top);
    buttons.push_back(std::move(clear));
    top += line;
    resize(width, top);
    height = top; // the server tells it later
}

void NotificationList::open_under(int middle, int top)
{
    const int screen = XDisplayWidth(display, XDefaultScreen(display));
    const int half = get_width() / 2;
    const int whole = get_width() + 2 * get_border();
    const int left = std::clamp(middle - half, 0, std::max(0, screen - whole));
    popup(left + half, top - get_border()); // popup() centers on x
}

std::vector<std::string> NotificationList::texts() const
{
    std::vector<std::string> rv;
    rv.reserve(buttons.size());
    for (const auto& button : buttons) {
        rv.push_back(button->get_text());
    }
    return rv;
}

const tiny::LabelButton* NotificationList::button(size_t index) const
{
    return index < buttons.size() ? buttons[index].get() : nullptr;
}

NotificationCounter::NotificationCounter():
    tiny::LabelButton(1, shell_theme.panel, "")
{
    name = "wm_notifications";
    set_border(0);
    // the room for the widest text, so the count does not move the clock
    set_text(text_of(100));
    resize(text_width() + 2 * get_padding(), shell_theme.panel);
    set_text("");
}

NotificationCounter::~NotificationCounter() = default;

void NotificationCounter::set_events(long mask)
{
    on_click.connect([this](const XEvent& e) { clicked(e); });
    tiny::LabelButton::set_events(mask);
}

std::string NotificationCounter::text_of(size_t count)
{
    // a big number does not fit the button
    return "\xE2\x97\x8F " +
           (count > 99 ? std::string("99+") : std::to_string(count));
}

void NotificationCounter::set_count(size_t count)
{
    const std::string label = text_of(count);
    if (label != get_text()) {
        set_text(label);
    }
}

void NotificationCounter::clicked(const XEvent& e)
{
    if (on_open) {
        on_open(e.xbutton.x_root - e.xbutton.x + width / 2,
                e.xbutton.y_root - e.xbutton.y + height);
    }
}

} // namespace tiny::wm
