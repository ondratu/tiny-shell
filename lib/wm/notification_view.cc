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

//! The text that fits `width` pixels in the font of a style
std::string fitted(::Display* display, const tiny::Style& style,
                   const std::string& text, int width)
{
    XftFont* font = style.get_font();
    return font == nullptr ? text : tiny::fit_text(display, font, text, width);
}

//! A button of a card: no border, its text `padding` from the left (-1 is
//! the middle)
std::unique_ptr<CardLine> make_line(int width, int height,
                                    const std::string& text, int padding)
{
    auto line = std::make_unique<CardLine>(width, height, text);
    line->set_border(0);
    line->set_text_padding(padding);
    line->set_style_override(&shell_theme.panel_widgets);
    return line;
}

//! The same in the font of the panel widgets, for the list
std::string fitted(::Display* display, const std::string& text, int width)
{
    return fitted(display, shell_theme.panel_widgets, text, width);
}

//! A line of the list: as high as an item of a menu
std::unique_ptr<tiny::LabelButton> make_line(int width, const std::string& text)
{
    return make_line(width, shell_theme.popup_item_height, text,
                     shell_theme.menu_padding);
}

//! The row with the name of the program and the cross
int header_height()
{
    return shell_theme.popup_item_height * 2 / 3;
}

//! The small icon of the program
int app_side()
{
    return header_height() - 4;
}

//! The picture of the notification
int image_side()
{
    return shell_theme.icon;
}

//! A place for a picture; the click is on the card. The picture is set when
//! it is realized (it needs a window), see `set_picture`.
std::unique_ptr<StatusIcon> make_picture(int width, int height,
                                         const std::function<void()>& pick)
{
    auto icon = std::make_unique<StatusIcon>("");
    // before it is realized: the size is not asked from the server
    icon->resize(width, height);
    icon->set_style_override(&shell_theme.panel_widgets);
    icon->on_button = [pick](const XButtonEvent& e) {
        if (e.type == ButtonRelease && e.button == Button1) {
            pick();
        }
    };
    return icon;
}

//! A column of a picture is a bit wider than it, so the text is not close
int column_of(int side)
{
    return side + shell_theme.menu_padding;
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

void CardLine::set_hover(bool over)
{
    is_hover = over;
    if (is_maped) {
        on_expose(XEvent{}, nullptr);
    }
}

void NotificationToasts::Card::set_hover(bool over) const
{
    for (CardLine* line : {header.get(), summary.get(), body.get()}) {
        if (line != nullptr) {
            line->set_hover(over);
        }
    }
    for (StatusIcon* icon : {app_icon.get(), image.get()}) {
        if (icon != nullptr) {
            icon->set_hover(over);
        }
    }
}

size_t NotificationToasts::Card::hovered() const
{
    size_t rv = 0;
    for (const CardLine* line : {header.get(), summary.get(), body.get()}) {
        rv += line != nullptr && line->is_hovered() ? 1 : 0;
    }
    for (const StatusIcon* icon : {app_icon.get(), image.get()}) {
        rv += icon != nullptr && icon->is_hovered() ? 1 : 0;
    }
    return rv;
}

size_t NotificationToasts::hovered_parts(size_t card) const
{
    return card < cards.size() ? cards[card].hovered() : 0;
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
        remove(card.header.get());
        remove(card.close.get());
        for (StatusIcon* icon : {card.app_icon.get(), card.image.get()}) {
            if (icon != nullptr) {
                remove(icon);
            }
        }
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
        const auto pick = [this, id] {
            if (on_pick) {
                on_pick(id);
            }
        };
        NotificationPictures shown_pictures;
        if (pictures) {
            shown_pictures = pictures(note, image_side(), app_side());
        }
        const bool has_image = shown_pictures.image.has_value() &&
                               shown_pictures.image->valid();
        const bool has_app =
                shown_pictures.app.has_value() && shown_pictures.app->valid();
        Card card;
        card.id = id;

        // the row with the program: its icon, its name and the cross
        const int header_h = header_height();
        const int app_column = has_app ? column_of(app_side()) : 0;
        const int name_padding = has_app ? pad / 2 : pad;
        const int name_width = wide - app_column - line;
        card.header = make_line(name_width, header_h,
                                fitted(display, shell_theme.panel_widgets,
                                       note.app_name,
                                       name_width - name_padding - pad / 2),
                                name_padding);
        card.header->on_click.connect([pick](const XEvent&) { pick(); });
        card.close = make_line(line, header_h, "\xC3\x97", -1);
        card.close->on_click.connect([this, id](const XEvent&) {
            if (on_close) {
                on_close(id);
            }
        });
        add(card.header.get(), app_column, top);
        card.header->set_events();
        add(card.close.get(), wide - line, top);
        card.close->set_events();
        if (has_app) {
            card.app_icon = make_picture(app_column, header_h, pick);
            add(card.app_icon.get(), 0, top);
            card.app_icon->set_events();
            card.app_icon->set_picture(shown_pictures.app);
        }
        top += header_h;

        // the picture, next to the summary (bold) and the text
        const std::string text = first_line(note.body);
        const int text_height = (text.empty() ? 1 : 2) * line;
        const int block =
                std::max(text_height, has_image ? column_of(image_side()) : 0);
        // what the block has more than the text goes around the text
        const int extra = block - text_height;
        const int text_left = has_image ? column_of(image_side()) : 0;
        const int text_wide = wide - text_left;
        const int text_padding = has_image ? pad / 2 : pad;
        const std::string heading =
                note.summary.empty() ? note.app_name : note.summary;
        const int summary_height = line + (text.empty() ? extra : extra / 2);
        card.summary =
                make_line(text_wide, summary_height,
                          fitted(display, shell_theme.panel_title, heading,
                                 text_wide - text_padding - pad / 2),
                          text_padding);
        card.summary->on_click.connect([pick](const XEvent&) { pick(); });
        add(card.summary.get(), text_left, top);
        // `add` gives the style of the card, the summary is bold
        card.summary->set_style_override(&shell_theme.panel_title);
        card.summary->set_events();
        if (!text.empty()) {
            card.body =
                    make_line(text_wide, line + extra - extra / 2,
                              fitted(display, shell_theme.panel_widgets, text,
                                     text_wide - text_padding - pad / 2),
                              text_padding);
            card.body->on_click.connect([pick](const XEvent&) { pick(); });
            add(card.body.get(), text_left, top + summary_height);
            card.body->set_events();
        }
        if (has_image) {
            card.image = make_picture(text_left, block, pick);
            add(card.image.get(), 0, top);
            card.image->set_events();
            card.image->set_picture(shown_pictures.image);
        }
        top += block;

        std::vector<const NotificationAction*> actions;
        for (const NotificationAction& action : note.actions) {
            if (action.key != NotificationCenter::default_action) {
                actions.push_back(&action);
            }
        }
        if (!actions.empty()) {
            const int each = wide / static_cast<int>(actions.size());
            int left = 0;
            for (const NotificationAction* action : actions) {
                auto button = std::make_unique<tiny::LabelButton>(
                        each, line,
                        fitted(display, shell_theme.panel_widgets,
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
        // the card is one thing: a part lights all the others of the name,
        // the text and the pictures (not the cross, which is a button)
        const auto light = [this, id](bool over) {
            for (const Card& each : cards) {
                if (each.id == id) {
                    each.set_hover(over);
                }
            }
        };
        const auto entered = [light](const XEvent&) { light(true); };
        const auto left = [light](const XEvent&) { light(false); };
        for (CardLine* part :
             {card.header.get(), card.summary.get(), card.body.get()}) {
            if (part != nullptr) {
                part->on_enter.connect(entered);
                part->on_leave.connect(left);
            }
        }
        for (StatusIcon* icon : {card.app_icon.get(), card.image.get()}) {
            if (icon != nullptr) {
                icon->on_hover = light;
            }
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

const tiny::LabelButton* NotificationToasts::header(size_t card) const
{
    return card < cards.size() ? cards[card].header.get() : nullptr;
}

const tiny::LabelButton* NotificationToasts::close_button(size_t card) const
{
    return card < cards.size() ? cards[card].close.get() : nullptr;
}

const tiny::LabelButton* NotificationToasts::title(size_t card) const
{
    return card < cards.size() ? cards[card].summary.get() : nullptr;
}

const tiny::LabelButton* NotificationToasts::body(size_t card) const
{
    return card < cards.size() ? cards[card].body.get() : nullptr;
}

const tiny::LabelButton* NotificationToasts::action_button(size_t card,
                                                           size_t index) const
{
    return card < cards.size() && index < cards[card].buttons.size()
                   ? cards[card].buttons[index].get()
                   : nullptr;
}

const StatusIcon* NotificationToasts::image(size_t card) const
{
    return card < cards.size() ? cards[card].image.get() : nullptr;
}

const StatusIcon* NotificationToasts::app_icon(size_t card) const
{
    return card < cards.size() ? cards[card].app_icon.get() : nullptr;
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
