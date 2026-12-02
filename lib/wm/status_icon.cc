#include "wm/status_icon.h"

#include <filesystem>
#include <system_error>

namespace tiny::wm {

namespace {

//! A file that can be read at once: a pipe or a device would stop the loop
bool is_file(const std::string& path)
{
    std::error_code error;
    return std::filesystem::is_regular_file(path, error);
}

bool is_symbolic(const std::string& path)
{
    return std::filesystem::path(path).stem().string().find("-symbolic") !=
           std::string::npos;
}

std::optional<image::Image> load(const std::string& file, int size,
                                 unsigned long text)
{
    if (file.empty() || !is_file(file)) {
        return std::nullopt;
    }
    auto picture = image::load_image(file, size);
    if (picture) {
        picture = image::scale_image(*picture, size);
    }
    if (picture && is_symbolic(file)) {
        picture = image::tint(*picture, static_cast<uint32_t>(text));
    }
    return picture;
}

} // namespace

std::string status_icon_file(const std::string& name,
                             const std::string& theme_path,
                             const xdg::IconTheme& theme, int size)
{
    if (name.empty()) {
        return {};
    }
    if (name.front() == '/') {
        return is_file(name) ? name : std::string();
    }
    if (name.find('/') != std::string::npos) {
        return {};
    }
    if (!theme_path.empty() && theme_path.front() == '/') {
        for (const char* extension : {".png", ".svg", ".xpm"}) {
            std::string file = theme_path;
            file.append("/").append(name).append(extension);
            if (is_file(file)) {
                return file;
            }
        }
        // read every time: programs write new files there while they run
        const xdg::IconTheme own({theme_path}, {theme_path});
        const std::string file = own.find(name, size);
        if (!file.empty()) {
            return file;
        }
    }
    std::string file = theme.find(name, size);
    if (file.empty()) {
        file = theme.find(name + "-symbolic", size);
    }
    return file;
}

std::optional<image::Image> status_icon_image(const StatusItem& item, int size,
                                              const xdg::IconTheme& theme,
                                              const SymbolicIcons& symbols,
                                              unsigned long text)
{
    const auto of = [&](const std::string& name, const image::Image& pixels) {
        auto rv =
                load(status_icon_file(name, item.icon_theme_path, theme, size),
                     size, text);
        if (!rv && pixels.valid()) {
            rv = image::scale_image(pixels, size);
        }
        return rv;
    };
    std::optional<image::Image> rv;
    if (item.needs_attention()) {
        rv = of(item.attention_icon_name, item.attention_icon);
    }
    if (!rv) {
        rv = of(item.icon_name, item.icon);
    }
    if (!rv) {
        rv = symbols.render("application-x-executable", size, text);
    }
    return rv;
}

} // namespace tiny::wm
