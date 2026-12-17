#include "wm/notification_view.h"

#include <algorithm>

#include "wm/notification_center.h"
#include "wm/shell_theme.h"
#include "x_util.h"

namespace tiny::wm {

namespace {

//! The width of a card, in lines of a menu
constexpr int card_lines_wide = 13;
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

//! The width of a text in the font of the panel widgets
int text_wide(const std::string& text)
{
    XftFont* font = shell_theme.panel_widgets.get_font();
    if (font == nullptr) {
        return 0;
    }
    XGlyphInfo extents;
    XftTextExtentsUtf8(tiny::get_display(), font,
                       reinterpret_cast<const FcChar8*>(text.c_str()),
                       static_cast<int>(text.size()), &extents);
    return extents.xOff;
}

//! What cards of a program are put together by: the name, or the desktop file
//! when it has none; empty for a program that is not known
const std::string& group_key(const Notification& note)
{
    return note.app_name.empty() ? note.desktop_entry : note.app_name;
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

void CardLine::set_hover(bool over)
{
    is_hover = over;
    if (is_maped) {
        on_expose(XEvent{}, nullptr);
    }
}

void NotificationCards::Card::set_hover(bool over) const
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

size_t NotificationCards::Card::hovered() const
{
    size_t rv = 0;
    for (const CardLine* line : {header.get(), summary.get(), body.get()}) {
        rv += line != nullptr && line->is_hovered() ? 1U : 0U;
    }
    for (const StatusIcon* icon : {app_icon.get(), image.get()}) {
        rv += icon != nullptr && icon->is_hovered() ? 1U : 0U;
    }
    return rv;
}

size_t NotificationCards::hovered_parts(size_t card) const
{
    return card < cards.size() ? cards[card].hovered() : 0;
}

NotificationCards::NotificationCards(tiny::Container& host_arg): host(host_arg)
{}

NotificationCards::~NotificationCards() = default;

int NotificationCards::add(const Notification& note, int first, int wide)
{
    ::Display* display = tiny::get_display();
    const int line = shell_theme.popup_item_height;
    const int pad = shell_theme.menu_padding;
    int top = first;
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
    const bool has_image =
            shown_pictures.image.has_value() && shown_pictures.image->valid();
    const bool has_app =
            shown_pictures.app.has_value() && shown_pictures.app->valid();
    Card card;
    card.id = id;

    // the row with the program: its icon, its name and the cross
    const int header_h = header_height();
    const int app_column = has_app ? column_of(app_side()) : 0;
    const int name_padding = has_app ? pad / 2 : pad;
    const int name_width = wide - app_column - line;
    std::string heading_text = show_name ? note.app_name : std::string();
    if (show_age) {
        const std::string age = notification_age_text(
                note.received, std::chrono::system_clock::now());
        if (!age.empty()) {
            heading_text += (heading_text.empty() ? "" : " \xC2\xB7 ") + age;
        }
    }
    card.header =
            make_line(name_width, header_h,
                      fitted(display, shell_theme.panel_widgets, heading_text,
                             name_width - name_padding - pad / 2),
                      name_padding);
    card.header->on_click.connect([pick](const XEvent&) { pick(); });
    card.close = make_line(line, header_h, "\xC3\x97", -1);
    card.close->on_click.connect([this, id](const XEvent&) {
        if (on_close) {
            on_close(id);
        }
    });
    host.add(card.header.get(), x_offset + app_column, top);
    card.header->set_events();
    host.add(card.close.get(), x_offset + wide - line, top);
    card.close->set_events();
    if (has_app) {
        card.app_icon = make_picture(app_column, header_h, pick);
        host.add(card.app_icon.get(), x_offset, top);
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
    card.summary = make_line(text_wide, summary_height,
                             fitted(display, shell_theme.panel_title, heading,
                                    text_wide - text_padding - pad / 2),
                             text_padding);
    card.summary->on_click.connect([pick](const XEvent&) { pick(); });
    host.add(card.summary.get(), x_offset + text_left, top);
    // `add` gives the style of the card, the summary is bold
    card.summary->set_style_override(&shell_theme.panel_title);
    card.summary->set_events();
    if (!text.empty()) {
        card.body = make_line(text_wide, line + extra - extra / 2,
                              fitted(display, shell_theme.panel_widgets, text,
                                     text_wide - text_padding - pad / 2),
                              text_padding);
        card.body->on_click.connect([pick](const XEvent&) { pick(); });
        host.add(card.body.get(), x_offset + text_left, top + summary_height);
        card.body->set_events();
    }
    if (has_image) {
        card.image = make_picture(text_left, block, pick);
        host.add(card.image.get(), x_offset, top);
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
        // the buttons are as wide as their texts, at the right; the rest of
        // the row has the color of the card
        card.button_row = std::make_unique<tiny::Label>(wide, line);
        host.add(card.button_row.get(), x_offset, top);
        std::vector<std::string> labels;
        std::vector<int> sizes;
        int total = 0;
        const int gap = pad / 2;
        for (const NotificationAction* action : actions) {
            labels.push_back(action->label.empty() ? action->key
                                                   : action->label);
            XGlyphInfo extents;
            if (XftFont* font = shell_theme.panel_widgets.get_font()) {
                XftTextExtentsUtf8(
                        display, font,
                        reinterpret_cast<const FcChar8*>(labels.back().c_str()),
                        static_cast<int>(labels.back().size()), &extents);
            } else {
                extents.xOff = 0;
            }
            sizes.push_back(extents.xOff + 4 * pad);
            total += sizes.back() + gap;
        }
        // too many or too long: they share the row
        const double scale =
                total > wide ? static_cast<double>(wide) / total : 1.0;
        int left = x_offset + wide;
        for (size_t i = actions.size(); i-- > 0;) {
            const int each =
                    std::max(1, static_cast<int>(sizes[i] * scale) - gap);
            left -= each + gap;
            auto button = std::make_unique<tiny::LabelButton>(
                    each, line - 2 * gap,
                    fitted(display, shell_theme.panel_widgets, labels[i],
                           each - 2 * pad));
            button->set_style_override(&shell_theme.panel_widgets);
            const std::string key = actions[i]->key;
            button->on_click.connect([this, id, key](const XEvent&) {
                if (on_action) {
                    on_action(id, key);
                }
            });
            host.add(button.get(), left, top + gap);
            button->set_events();
            card.buttons.insert(card.buttons.begin(), std::move(button));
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
    cards.push_back(std::move(card));
    return top - first;
}

void NotificationCards::clear()
{
    for (const Card& card : cards) {
        host.remove(card.header.get());
        host.remove(card.close.get());
        for (StatusIcon* icon : {card.app_icon.get(), card.image.get()}) {
            if (icon != nullptr) {
                host.remove(icon);
            }
        }
        host.remove(card.summary.get());
        if (card.body) {
            host.remove(card.body.get());
        }
        if (card.button_row) {
            host.remove(card.button_row.get());
        }
        for (const auto& button : card.buttons) {
            host.remove(button.get());
        }
    }
    cards.clear();
}

int NotificationCards::most_height_of(const Notification& note)
{
    const int line = shell_theme.popup_item_height;
    const int rv = header_height() +
                   std::max((first_line(note.body).empty() ? 1 : 2) * line,
                            column_of(image_side()));
    for (const NotificationAction& action : note.actions) {
        if (action.key != NotificationCenter::default_action) {
            return rv + line;
        }
    }
    return rv;
}

const tiny::LabelButton* NotificationCards::header(size_t card) const
{
    return card < cards.size() ? cards[card].header.get() : nullptr;
}

const tiny::LabelButton* NotificationCards::close_button(size_t card) const
{
    return card < cards.size() ? cards[card].close.get() : nullptr;
}

const tiny::LabelButton* NotificationCards::title(size_t card) const
{
    return card < cards.size() ? cards[card].summary.get() : nullptr;
}

const tiny::LabelButton* NotificationCards::body(size_t card) const
{
    return card < cards.size() ? cards[card].body.get() : nullptr;
}

const tiny::LabelButton* NotificationCards::action_button(size_t card,
                                                          size_t index) const
{
    return card < cards.size() && index < cards[card].buttons.size()
                   ? cards[card].buttons[index].get()
                   : nullptr;
}

const StatusIcon* NotificationCards::image(size_t card) const
{
    return card < cards.size() ? cards[card].image.get() : nullptr;
}

const StatusIcon* NotificationCards::app_icon(size_t card) const
{
    return card < cards.size() ? cards[card].app_icon.get() : nullptr;
}

std::vector<std::string> NotificationCards::action_texts() const
{
    std::vector<std::string> rv;
    for (const Card& card : cards) {
        for (const auto& button : card.buttons) {
            rv.push_back(button->get_text());
        }
    }
    return rv;
}

NotificationToasts::NotificationToasts():
    tiny::Container(1, 1, "wm_notification_toasts"), cards(*this)
{
    set_style_override(&shell_theme.panel_widgets);
    cards.on_pick = [this](uint32_t id) {
        if (on_pick) {
            on_pick(id);
        }
    };
    cards.on_action = [this](uint32_t id, const std::string& key) {
        if (on_action) {
            on_action(id, key);
        }
    };
    cards.on_close = [this](uint32_t id) {
        if (on_close) {
            on_close(id);
        }
    };
    cards.pictures = [this](const Notification& note, int image_side,
                            int app_side) {
        return pictures ? pictures(note, image_side, app_side)
                        : NotificationPictures{};
    };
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

void NotificationToasts::update(const NotificationStore& store,
                                const tiny::Rect& area)
{
    if (!is_realized) {
        return error("tiny::wm::NotificationToasts must be realized");
    }
    cards.clear();
    ids.clear();
    const int wide = card_width();
    int top = 0;
    const auto& entries = store.entries();
    for (auto it = entries.rbegin();
         it != entries.rend() && ids.size() < max_shown; ++it) {
        if (!it->popup) {
            continue;
        }
        top += cards.add(it->notification, top, wide) + card_gap;
        ids.push_back(it->notification.id);
    }
    if (ids.empty()) {
        unmap();
        return;
    }
    top -= card_gap;
    const int margin = shell_theme.menu_padding;
    // in the middle of the work area, under the panel
    const int left = std::max(area.x, area.x + (area.width - wide) / 2);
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
    return cards.action_texts();
}

std::vector<Notification>
NotificationListView::notes_of(const NotificationStore& store)
{
    std::vector<Notification> rv;
    const auto& entries = store.entries();
    rv.reserve(entries.size());
    for (auto it = entries.rbegin(); it != entries.rend(); ++it) {
        rv.push_back(it->notification);
    }
    return rv;
}

int NotificationListView::width()
{
    return card_width();
}

NotificationListView::NotificationListView(tiny::Container& host_arg,
                                           std::vector<Notification> notes_arg):
    host(host_arg), notes(std::move(notes_arg)), cards(host_arg)
{
    // the cards of a program together, the program with the newest card first
    std::vector<Notification> ordered;
    std::vector<bool> taken(notes.size(), false);
    for (size_t i = 0; i < notes.size(); ++i) {
        if (taken[i]) {
            continue;
        }
        ordered.push_back(notes[i]);
        const std::string& key = group_key(notes[i]);
        for (size_t j = i + 1; !key.empty() && j < notes.size(); ++j) {
            if (!taken[j] && group_key(notes[j]) == key) {
                taken[j] = true;
                ordered.push_back(notes[j]);
            }
        }
    }
    notes = std::move(ordered);
    cards.show_age = true;
    cards.on_pick = [this](uint32_t id) {
        if (on_pick) {
            on_pick(id);
        }
    };
    cards.on_action = [this](uint32_t id, const std::string& key) {
        if (on_action) {
            on_action(id, key);
        }
    };
    cards.on_close = [this](uint32_t id) {
        if (on_close) {
            on_close(id);
        }
    };
    cards.pictures = [this](const Notification& note, int image_side,
                            int app_side) {
        return pictures ? pictures(note, image_side, app_side)
                        : NotificationPictures{};
    };
}

NotificationListView::~NotificationListView() = default;

void NotificationListView::add_group_heading(const std::string& name,
                                             size_t count, bool open, int left,
                                             int top, int wide)
{
    const int pad = shell_theme.menu_padding;
    const int height = header_height();
    Group group;
    group.key = name;
    for (const Notification& note : notes) {
        if (group_key(note) == name) {
            group.ids.push_back(note.id);
        }
    }
    const std::string clear_text = "Clear";
    const int clear_wide = std::min(wide / 2, text_wide(clear_text) + 4 * pad);
    group.title = make_line(wide - clear_wide, height,
                            fitted(tiny::get_display(), shell_theme.panel_title,
                                   (open ? "- " : "+ ") + name + " (" +
                                           std::to_string(count) + ")",
                                   wide - clear_wide - pad - pad / 2),
                            pad);
    group.clear = make_line(clear_wide, height, clear_text, -1);
    host.add(group.title.get(), left, top);
    // `add` gives the style of the list, the name of the program is bold
    group.title->set_style_override(&shell_theme.panel_title);
    group.title->set_events();
    host.add(group.clear.get(), left + wide - clear_wide, top);
    group.clear->set_events();
    const size_t index = groups.size();
    group.title->on_click.connect([this, index, open](const XEvent&) {
        if (on_toggle_group) {
            on_toggle_group(groups[index].key, !open);
        }
    });
    group.clear->on_click.connect([this, index](const XEvent&) {
        if (on_clear_group) {
            on_clear_group(groups[index].ids);
        }
    });
    groups.push_back(std::move(group));
}

std::vector<std::string> NotificationListView::group_headings() const
{
    std::vector<std::string> rv;
    rv.reserve(groups.size());
    for (const Group& group : groups) {
        rv.push_back(group.title->get_text());
    }
    return rv;
}

const tiny::LabelButton*
NotificationListView::group_title_button(size_t group) const
{
    return group < groups.size() ? groups[group].title.get() : nullptr;
}

const tiny::LabelButton*
NotificationListView::group_clear_button(size_t group) const
{
    return group < groups.size() ? groups[group].clear.get() : nullptr;
}

int NotificationListView::build(int left, int top, int room)
{
    const int line = shell_theme.popup_item_height;
    const int inner = card_width();
    cards.x_offset = left;
    const int first = top;
    const int pad = shell_theme.menu_padding;
    bool group_open = true;
    for (size_t i = 0; i < notes.size(); ++i) {
        const Notification& note = notes[i];
        const std::string& key = group_key(note);
        const bool same_as_before =
                i > 0 && !key.empty() && group_key(notes[i - 1]) == key;
        // a heading for the cards of a program, when it has more of them
        size_t in_group = 0;
        if (!key.empty() && !same_as_before) {
            for (const Notification& other : notes) {
                in_group += group_key(other) == key ? 1U : 0U;
            }
        }
        const bool starts_group = in_group > 1;
        if (starts_group) {
            const auto choice = group_choices.find(key);
            group_open = choice != group_choices.end() ? choice->second
                                                       : in_group <= fold_over;
        }
        // a folded group has only its first, the newest card
        if (same_as_before && !group_open) {
            continue;
        }
        if (cards.size() >= max_cards) {
            break;
        }
        const int heading_height =
                starts_group ? header_height() + card_gap : 0;
        const int most = NotificationCards::most_height_of(note);
        if (cards.size() > 0 &&
            top - first + heading_height + most + card_gap + line > room) {
            break;
        }
        if (starts_group) {
            add_group_heading(key, in_group, group_open, left, top, inner);
            top += heading_height;
        }
        cards.show_name = !(same_as_before || starts_group);
        top += cards.add(note, top, inner) + card_gap;
    }
    cards.show_name = true;
    // a button in the middle of a row of its own, as wide as its text
    footer = std::make_unique<tiny::Label>(inner, line + pad);
    host.add(footer.get(), left, top);
    const std::string text = "Dismiss All";
    const int text_wide_px = text_wide(text);
    const int button_wide = std::min(inner, text_wide_px + 6 * pad);
    clear_line = std::make_unique<tiny::LabelButton>(button_wide, line, text);
    clear_line->set_style_override(&shell_theme.panel_widgets);
    clear_line->on_click.connect([this](const XEvent&) {
        if (on_clear) {
            on_clear();
        }
    });
    host.add(clear_line.get(), left + (inner - button_wide) / 2, top + pad / 2);
    top += line + pad;
    return top - first;
}

namespace {

constexpr const char* bell_icon = "preferences-system-notifications";
constexpr const char* quiet_bell_icon = "notifications-disabled";

tiny::plugin::ItemIcon bell_of(SymbolicIcons* icons)
{
    tiny::plugin::ItemIcon icon;
    icon.name = bell_icon;
    icon.room = true;
    icon.icons = icons;
    return icon;
}

} // namespace

NotificationCounter::NotificationCounter(SymbolicIcons* icons):
    tiny::plugin::PluginButton("0", "99+", bell_of(icons)), bell_name(bell_icon)
{
    name = "wm_notifications";
}

NotificationCounter::~NotificationCounter() = default;

void NotificationCounter::set_events(long mask)
{
    on_click.connect([this](const XEvent& e) { clicked(e); });
    tiny::plugin::PluginButton::set_events(mask);
}

std::string NotificationCounter::text_of(size_t count)
{
    // a big number does not fit the button
    return count > 99 ? std::string("99+") : std::to_string(count);
}

void NotificationCounter::set_count(size_t count)
{
    const std::string label = text_of(count);
    if (label != get_text()) {
        set_text(label);
    }
}

void NotificationCounter::set_quiet(bool quiet)
{
    bell_name = quiet ? quiet_bell_icon : bell_icon;
    set_icon(bell_name, "");
}

void NotificationCounter::clicked(const XEvent&) const
{
    if (on_open) {
        on_open();
    }
}

} // namespace tiny::wm
