#include "demo/main_window.h"

#include <algorithm>
#include <utility>

#include "theme.h"

namespace tiny::demo {

namespace {

// at the scale 1
constexpr int start_width = 860;
constexpr int margin = 12;
constexpr int gap = 8;
constexpr int row_height = 30;
constexpr int title_width = 190;
constexpr int controls_width = 380;
constexpr int button_width = 120;
constexpr int switch_width = 52;
constexpr int detail_lines = 5;
constexpr int min_status_width = 220;
constexpr int status_left = margin + title_width + controls_width + gap;

int px(int value)
{
    return tiny::scaled(value, tiny::theme.scale_factor);
}

int top_of(size_t row)
{
    return px(margin) + static_cast<int>(row) * px(row_height + gap);
}

int line_height()
{
    const XftFont* font = tiny::theme.widget.get_font();
    return font->ascent + font->descent;
}

} // namespace

MainWindow::MainWindow(tiny::Display& display_arg, std::vector<Row> rows,
                       Run run_arg):
    DemoWindow(display_arg), run(std::move(run_arg))
{
    const int high = top_of(std::max<size_t>(rows.size(), 1)) +
                     detail_lines * line_height() + px(margin);
    create({"Tiny Demo", "tiny-demo", "TinyDemo", px(start_width), high,
            px(status_left + min_status_width), high, 0, false});
    shown.reserve(rows.size());
    for (Row& row : rows) {
        shown.push_back({std::move(row), nullptr, {}, nullptr, nullptr, "", 0});
        build(shown.size() - 1);
    }
    sync();
}

MainWindow::~MainWindow() = default;

void MainWindow::build(size_t index)
{
    Shown& one = shown[index];
    const int y = top_of(index);
    const int high = px(row_height);
    one.title =
            std::make_unique<tiny::Label>(px(title_width), high, one.row.title);
    one.title->realize(window, px(margin), y);
    one.title->map();
    int x = px(margin + title_width);
    if (one.row.toggle) {
        one.toggle = std::make_unique<tiny::Switch>(px(switch_width), high);
        one.toggle->realize(window, x, y);
        one.toggle->on_toggle.connect([this, index](const XEvent&) {
            const Shown& clicked = shown[index];
            start(index, clicked.toggle->is_on() ? clicked.row.toggle->on
                                                 : clicked.row.toggle->off);
        });
        one.toggle->map();
        x += px(switch_width + gap);
    }
    for (const Row::Action& action : one.row.actions) {
        auto button = std::make_unique<tiny::LabelButton>(px(button_width),
                                                          high, action.label);
        button->realize(window, x, y);
        button->on_click.connect(
                [this, index, command = action.command](const XEvent&) {
                    start(index, command);
                });
        button->map();
        one.buttons.push_back(std::move(button));
        x += px(button_width + gap);
    }
    one.status = std::make_unique<tiny::Label>(
            std::max(1, width - px(status_left + margin)), high);
    one.status->realize(window, px(status_left), y);
    one.status->map();
}

void MainWindow::start(size_t index, const std::string& command)
{
    ++shown[index].waiting;
    shown[index].text = "\xE2\x80\xA6";
    show_status(shown[index]);
    run(command, [this, index, command](const Result& result) {
        Shown& one = shown[index];
        --one.waiting;
        std::string text = outcome_name(result.outcome);
        if (!result.reason.empty()) {
            text += ": " + result.reason;
        }
        text += " " + result.data.dump();
        one.text = text;
        show_status(one);
        show_detail(command + "\n" + text);
        sync();
    });
}

void MainWindow::show_status(Shown& one)
{
    const int room = one.status->get_width() - 2 * one.status->get_padding();
    one.status->set_text(fit(tiny::theme.widget.get_font(), one.text, room));
}

void MainWindow::show_detail(const std::string& text)
{
    detail = text;
    update();
}

void MainWindow::paint()
{
    DemoWindow::paint();
    XftFont* font = tiny::theme.widget.get_font();
    const auto state = static_cast<uint8_t>(tiny::Style::State::Normal);
    const int room = std::max(1, width - 2 * px(margin));
    std::vector<std::string> lines = wrap(font, detail, room);
    if (lines.size() > detail_lines) {
        lines.resize(detail_lines);
        lines.back() = fit(font, lines.back() + "\xE2\x80\xA6", room);
    }
    int baseline = top_of(shown.size()) + font->ascent;
    for (const std::string& line : lines) {
        text_at(font, color(tiny::theme.widget.get_fg(state)), px(margin),
                baseline, line);
        baseline += line_height();
    }
}

void MainWindow::tell(const std::string& event, const Json& data)
{
    for (Shown& one : shown) {
        if (!one.row.events.empty() && event.rfind(one.row.events, 0) == 0 &&
            data.dump().find(one.row.marked) != std::string::npos) {
            one.text = event + " " + data.dump();
            show_status(one);
            show_detail(one.text);
        }
    }
    sync();
}

void MainWindow::sync()
{
    for (Shown& one : shown) {
        if (one.toggle && one.row.toggle && one.waiting == 0) {
            one.toggle->set_on(one.row.toggle->is_on());
        }
    }
}

void MainWindow::restyle()
{
    for (Shown& one : shown) {
        one.title->restyle();
        if (one.toggle) {
            one.toggle->restyle();
        }
        for (const auto& button : one.buttons) {
            button->restyle();
        }
        one.status->restyle();
    }
    DemoWindow::restyle();
}

const std::string& MainWindow::status(size_t row) const
{
    return shown.at(row).text;
}

tiny::Switch* MainWindow::toggle(size_t row)
{
    return shown.at(row).toggle.get();
}

tiny::LabelButton* MainWindow::button(size_t row, size_t action)
{
    const auto& buttons = shown.at(row).buttons;
    return action < buttons.size() ? buttons[action].get() : nullptr;
}

void MainWindow::on_resize(int w, int)
{
    const int wide = std::max(1, w - px(status_left + margin));
    for (Shown& one : shown) {
        one.status->resize(wide, px(row_height));
        // the width of the label follows when its event comes
        one.status->set_text(fit(tiny::theme.widget.get_font(), one.text,
                                 wide - 2 * one.status->get_padding()));
    }
}

} // namespace tiny::demo
