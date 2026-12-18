#include "app/about.h"

#include <X11/keysym.h>

#include <algorithm>
#include <cmath>

namespace tiny::app {

std::vector<std::string> about_lines(const std::string& version,
                                     const wm::SystemInfo& info)
{
    std::vector<std::string> lines = {
            "A small window manager and shell for X11", "Version " + version,
            info.name.empty() ? "System unknown" : info.name};
    if (!info.kernel.empty()) {
        lines.push_back(info.kernel + (info.machine.empty()
                                               ? ""
                                               : " (" + info.machine + ")"));
    }
    lines.emplace_back(about_license);
    lines.emplace_back(about_project);
    return lines;
}

AboutMetrics AboutMetrics::scaled(double factor)
{
    const auto px = [factor](int value) {
        return std::max(1, static_cast<int>(std::lround(value * factor)));
    };
    AboutMetrics m;
    m.margin = px(m.margin);
    m.logo_size = px(m.logo_size);
    m.title_size = px(m.title_size);
    m.line_size = px(m.line_size);
    m.line_gap = px(m.line_gap);
    m.button_width = px(m.button_width);
    m.button_height = px(m.button_height);
    m.window_width = px(m.window_width);
    return m;
}

int AboutMetrics::window_height(size_t lines) const
{
    const int lines_height = static_cast<int>(lines) * (line_size + line_gap);
    return margin + logo_size + margin + title_size + line_gap + lines_height +
           margin + button_height + margin;
}

Rect AboutMetrics::button(int width, int height) const
{
    return {(width - button_width) / 2, height - margin - button_height,
            button_width, button_height};
}

bool about_closes(unsigned long keysym, bool control)
{
    return keysym == XK_Escape || keysym == XK_Return ||
           keysym == XK_KP_Enter ||
           (control && (keysym == XK_q || keysym == XK_w));
}

} // namespace tiny::app
