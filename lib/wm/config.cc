#include "wm/config.h"

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>

#include "ini.h"
#include "text.h"
#include "wm/cursor_theme.h"
#include "wm/gtk_theme.h"
#include "wm/keyboard.h"
#include "xdg/application_launch.h"
#include "xdg/dirs.h"

namespace tiny::wm {

namespace {

constexpr double max_scale = 16;

//! The content of a file, nothing when it can't be opened
std::optional<std::string> read_file(const std::string& file)
{
    FILE* in = fopen(file.c_str(), "r");
    if (in == nullptr) {
        return std::nullopt;
    }
    std::string text;
    char buffer[4096];
    size_t count;
    do { // a short read is the end (or an error)
        count = fread(buffer, 1, sizeof buffer, in);
        text.append(buffer, count);
    } while (count == sizeof buffer);
    fclose(in);
    return text;
}

} // namespace

bool valid_plugin_id(const std::string& text)
{
    return !text.empty() && text.size() <= 64 &&
           std::all_of(text.begin(), text.end(), [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                      c == '-' || c == '_';
           });
}

std::optional<double> parse_scale(const std::string& text)
{
    const std::string trimmed(trim(text));
    char* end = nullptr;
    const double scale = strtod(trimmed.c_str(), &end);
    if (end == trimmed.c_str() || *end != '\0' || !(scale > 0) ||
        scale > max_scale) {
        return std::nullopt;
    }
    return scale;
}

XftChoices scale_choices()
{
    static constexpr XftChoice scales[] = {{"1", "100 %"},
                                           {"1.25", "125 %"},
                                           {"1.5", "150 %"},
                                           {"2", "200 %"},
                                           {"2.5", "250 %"}};
    return {std::begin(scales), std::end(scales)};
}

std::string scale_label(const std::string& text)
{
    const auto scale = parse_scale(text);
    if (!scale) {
        return text;
    }
    return std::to_string(std::lround(*scale * 100)) + " %";
}

std::optional<double> parse_font_size(const std::string& text)
{
    const std::string trimmed(trim(text));
    char* end = nullptr;
    const double size = strtod(trimmed.c_str(), &end);
    if (end == trimmed.c_str() || *end != '\0' || !(size >= min_font_size) ||
        size > max_font_size) {
        return std::nullopt;
    }
    return size;
}

bool valid_font_style(const std::string& text)
{
    return std::none_of(text.begin(), text.end(), [](char c) {
        return std::iscntrl(static_cast<unsigned char>(c)) != 0;
    });
}

bool valid_font(const std::string& text)
{
    const std::string_view font = trim(text);
    return !font.empty() && std::none_of(font.begin(), font.end(), [](char c) {
        return std::iscntrl(static_cast<unsigned char>(c)) != 0;
    });
}

XftChoices xft_choices(XftOption option)
{
    static constexpr XftChoice antialias[] = {
            {"", "Default"}, {"yes", "On"}, {"no", "Off"}};
    static constexpr XftChoice hinting[] = {{"", "Default"},
                                            {"none", "None"},
                                            {"slight", "Slight"},
                                            {"medium", "Medium"},
                                            {"full", "Full"}};
    static constexpr XftChoice rgba[] = {
            {"", "Default"},          {"none", "None (grayscale)"},
            {"rgb", "RGB"},           {"bgr", "BGR"},
            {"vrgb", "Vertical RGB"}, {"vbgr", "Vertical BGR"}};
    switch (option) {
        case XftOption::Antialias:
            return {std::begin(antialias), std::end(antialias)};
        case XftOption::Hinting:
            return {std::begin(hinting), std::end(hinting)};
        case XftOption::Rgba:
            break;
    }
    return {std::begin(rgba), std::end(rgba)};
}

const char* xft_key(XftOption option)
{
    switch (option) {
        case XftOption::Antialias:
            return "antialias";
        case XftOption::Hinting:
            return "hinting";
        case XftOption::Rgba:
            break;
    }
    return "rgba";
}

bool valid_xft(XftOption option, const std::string& text)
{
    const XftChoices choices = xft_choices(option);
    return std::any_of(choices.begin(), choices.end(),
                       [&](const XftChoice& c) { return text == c.value; });
}

namespace {

//! Whether the text is the value of one of the choices
bool has_choice(const XftChoices& choices, const std::string& text)
{
    return std::any_of(choices.begin(), choices.end(),
                       [&](const XftChoice& c) { return text == c.value; });
}

} // namespace

XftChoices wallpaper_choices()
{
    static constexpr XftChoice modes[] = {
            {"", "Fill"}, {"center", "Center"}, {"tile", "Tile"}};
    return {std::begin(modes), std::end(modes)};
}

XftChoices dock_choices()
{
    static constexpr XftChoice modes[] = {
            {"", "Auto-hide"}, {"on", "On"}, {"off", "Off"}};
    return {std::begin(modes), std::end(modes)};
}

bool valid_dock_choice(const std::string& text)
{
    return has_choice(dock_choices(), text);
}

XftChoices clock_position_choices()
{
    static constexpr XftChoice choices[] = {
            {"", "Center"}, {"left", "Left"}, {"right", "Right"}};
    return {std::begin(choices), std::end(choices)};
}

bool valid_clock_position_choice(const std::string& text)
{
    return text == "center" || has_choice(clock_position_choices(), text);
}

XftChoices week_start_choices()
{
    static constexpr XftChoice choices[] = {{"", "Monday"},
                                            {"sunday", "Sunday"}};
    return {std::begin(choices), std::end(choices)};
}

bool valid_week_start_choice(const std::string& text)
{
    return text == "monday" || has_choice(week_start_choices(), text);
}

XftChoices notification_count_choices()
{
    static constexpr XftChoice choices[] = {
            {"", "Auto"}, {"always", "Always"}, {"never", "Never"}};
    return {std::begin(choices), std::end(choices)};
}

bool valid_notification_count_choice(const std::string& text)
{
    return text == "auto" || has_choice(notification_count_choices(), text);
}

XftChoices dock_bar_choices()
{
    static constexpr XftChoice bars[] = {
            {"", "Full height"}, {"half", "Half height"}, {"none", "No bar"}};
    return {std::begin(bars), std::end(bars)};
}

bool valid_dock_bar_choice(const std::string& text)
{
    return has_choice(dock_bar_choices(), text);
}

XftChoices dock_click_choices()
{
    static constexpr XftChoice clicks[] = {{"", "Minimize"}, {"focus", "Keep"}};
    return {std::begin(clicks), std::end(clicks)};
}

bool valid_dock_click_choice(const std::string& text)
{
    return text == "minimize" || has_choice(dock_click_choices(), text);
}

XftChoices hot_corner_choices()
{
    static constexpr XftChoice corners[] = {{"", "Nothing"},
                                            {"show-desktop", "Show desktop"}};
    return {std::begin(corners), std::end(corners)};
}

bool valid_hot_corner_choice(const std::string& text)
{
    return has_choice(hot_corner_choices(), text);
}

XftChoices look_choices()
{
    static constexpr XftChoice looks[] = {
            {"", "Follow the theme"}, {"light", "Light"}, {"dark", "Dark"}};
    return {std::begin(looks), std::end(looks)};
}

bool valid_look_choice(const std::string& text)
{
    return has_choice(look_choices(), text);
}

XftChoices style_choices()
{
    static constexpr XftChoice styles[] = {
            {"", "Dark"}, {"light", "Light"}, {"auto", "Automatic"}};
    return {std::begin(styles), std::end(styles)};
}

bool parse_day_time(const std::string& text, int& minutes)
{
    const std::string_view value = trim(text);
    const size_t colon = value.find(':');
    if (colon == std::string_view::npos || colon == 0 || colon > 2 ||
        value.size() - colon != 3) {
        return false;
    }
    int parts[2] = {0, 0};
    const std::string_view texts[2] = {value.substr(0, colon),
                                       value.substr(colon + 1)};
    for (int i = 0; i < 2; ++i) {
        for (const char c : texts[i]) {
            if (c < '0' || c > '9') {
                return false;
            }
            parts[i] = parts[i] * 10 + (c - '0');
        }
    }
    if (parts[0] > 23 || parts[1] > 59) {
        return false;
    }
    minutes = parts[0] * 60 + parts[1];
    return true;
}

std::string day_time_text(int minutes)
{
    char text[8];
    snprintf(text, sizeof text, "%02d:%02d", minutes / 60 % 24, minutes % 60);
    return text;
}

XftChoices day_time_choices()
{
    static const struct Times {
        std::string values[48];
        XftChoice choices[48];
        Times()
        {
            for (int i = 0; i < 48; ++i) {
                values[i] = day_time_text(i * 30);
                choices[i] = {values[i].c_str(), values[i].c_str()};
            }
        }
    } times;
    return {std::begin(times.choices), std::end(times.choices)};
}

bool valid_day_time_choice(const std::string& text)
{
    int minutes = 0;
    return parse_day_time(text, minutes);
}

Variant style_at(const Config& config, int minutes)
{
    const bool light =
            config.light_from <= config.light_to
                    ? minutes >= config.light_from && minutes < config.light_to
                    : minutes >= config.light_from || minutes < config.light_to;
    return light ? Variant::Light : Variant::Dark;
}

int local_minutes()
{
    const time_t now = time(nullptr);
    struct tm local = {};
    localtime_r(&now, &local);
    return local.tm_hour * 60 + local.tm_min;
}

bool valid_style_choice(const std::string& text)
{
    return has_choice(style_choices(), text);
}

XftChoices placement_choices()
{
    static constexpr XftChoice where[] = {{"", "Keep"},
                                          {"right", "Right of primary"},
                                          {"left", "Left of primary"},
                                          {"above", "Above primary"},
                                          {"below", "Below primary"}};
    return {std::begin(where), std::end(where)};
}

bool valid_placement_choice(const std::string& text)
{
    const XftChoices choices = placement_choices();
    return std::any_of(choices.begin(), choices.end(),
                       [&](const XftChoice& c) { return text == c.value; });
}

bool valid_clock_format(const std::string& text)
{
    return std::none_of(text.begin(), text.end(), [](char c) {
        return std::iscntrl(static_cast<unsigned char>(c)) != 0;
    });
}

namespace {

//! "never" is 0, one of the allowed numbers is itself; anything else is not
//! accepted
bool parse_allowed_minutes(std::string_view value,
                           std::initializer_list<int> allowed, int& minutes)
{
    if (value == "never") {
        minutes = 0;
        return true;
    }
    for (const int one : allowed) {
        if (value == std::to_string(one)) {
            minutes = one;
            return true;
        }
    }
    return false;
}

} // namespace

XftChoices lock_delay_choices()
{
    static constexpr XftChoice times[] = {
            {"", "Never"},       {"0", "Immediately"}, {"1", "1 minute"},
            {"2", "2 minutes"},  {"5", "5 minutes"},   {"10", "10 minutes"},
            {"30", "30 minutes"}};
    return {std::begin(times), std::end(times)};
}

bool valid_lock_delay_choice(const std::string& text)
{
    const XftChoices choices = lock_delay_choices();
    return text == "never" ||
           std::any_of(choices.begin(), choices.end(),
                       [&](const XftChoice& c) { return text == c.value; });
}

bool parse_lock_delay(const std::string& text, int& minutes)
{
    const std::string_view value = trim(text);
    if (value == "never") {
        minutes = -1;
        return true;
    }
    for (const int allowed : {0, 1, 2, 5, 10, 30}) {
        if (value == std::to_string(allowed)) {
            minutes = allowed;
            return true;
        }
    }
    return false;
}

XftChoices dpms_choices()
{
    static constexpr XftChoice yes_no[] = {{"yes", "Yes"}, {"no", "No"}};
    return {std::begin(yes_no), std::end(yes_no)};
}

bool valid_dpms_choice(const std::string& text)
{
    return text == "yes" || text == "no";
}

XftChoices display_off_choices()
{
    static constexpr XftChoice times[] = {
            {"", "Unchanged"},    {"never", "Never"},   {"5", "5 minutes"},
            {"10", "10 minutes"}, {"15", "15 minutes"}, {"30", "30 minutes"},
            {"60", "1 hour"}};
    return {std::begin(times), std::end(times)};
}

bool valid_display_off_choice(const std::string& text)
{
    const XftChoices choices = display_off_choices();
    return std::any_of(choices.begin(), choices.end(),
                       [&](const XftChoice& c) { return text == c.value; });
}

bool parse_display_off(const std::string& text, int& minutes)
{
    const std::string_view value = trim(text);
    if (value.empty()) {
        minutes = -1;
        return true;
    }
    return parse_allowed_minutes(value, {5, 10, 15, 30, 60}, minutes);
}

bool valid_pam_service(const std::string& text)
{
    return !text.empty() && std::none_of(text.begin(), text.end(), [](char c) {
        return std::isspace(static_cast<unsigned char>(c)) != 0 ||
               std::iscntrl(static_cast<unsigned char>(c)) != 0 || c == '/';
    });
}

bool valid_program_path(const std::string& text)
{
    return !text.empty() && std::none_of(text.begin(), text.end(), [](char c) {
        return std::iscntrl(static_cast<unsigned char>(c)) != 0;
    });
}

bool valid_wallpaper_mode(const std::string& text)
{
    const XftChoices choices = wallpaper_choices();
    return text == "fill" ||
           std::any_of(choices.begin(), choices.end(),
                       [&](const XftChoice& c) { return text == c.value; });
}

bool valid_wallpaper_file(const std::string& text)
{
    // a relative path would lead to another file for a program that starts
    // in another directory
    const bool absolute = text.empty() || text[0] == '/' || text == "~" ||
                          text.compare(0, 2, "~/") == 0;
    return absolute && std::none_of(text.begin(), text.end(), [](char c) {
               return std::iscntrl(static_cast<unsigned char>(c)) != 0;
           });
}

std::string default_wallpaper(Variant variant,
                              const std::vector<std::string>& data_dirs)
{
    const std::string name = variant == Variant::Light
                                     ? "tiny-shell-hazel-day-1920x1080.jpg"
                                     : "tiny-shell-hazel-night-1920x1080.jpg";
    for (const std::string& dir : data_dirs) {
        std::string file = dir + "/backgrounds/tiny-shell/";
        file += name;
        if (std::filesystem::is_regular_file(file)) {
            return file;
        }
    }
    return {};
}

std::string wallpaper_of(const Config& config, Variant variant,
                         const std::vector<std::string>& data_dirs)
{
    return config.wallpaper_set ? config.wallpaper_file
                                : default_wallpaper(variant, data_dirs);
}

std::vector<std::string> config_files(const char* config_home,
                                      const char* config_dirs, const char* home)
{
    std::vector<std::string> files;
    const auto dirs = xdg::config_dir_list(config_home, config_dirs, home);
    // the list starts with the user, the files are read from the other end
    for (auto it = dirs.rbegin(); it != dirs.rend(); ++it) {
        files.push_back(*it + (*it == "/" ? "" : "/") + "tiny-shell.ini");
    }
    return files;
}

std::string user_config_file(const char* config_home, const char* home)
{
    const auto absolute = [](const char* dir) {
        return dir != nullptr && dir[0] == '/';
    };
    std::string dir;
    if (absolute(config_home)) {
        dir = config_home;
    } else if (absolute(home)) {
        dir = std::string(home) + "/.config";
    } else {
        return {};
    }
    return dir + (dir.back() == '/' ? "" : "/") + "tiny-shell.ini";
}

namespace {

//! The ids of a list like `a.desktop;b.desktop`, with no blanks and repeats
std::vector<std::string> split_ids(std::string_view list)
{
    std::vector<std::string> ids;
    for (std::string& id : split(list, ';', true)) {
        if (std::find(ids.begin(), ids.end(), id) == ids.end()) {
            ids.push_back(std::move(id));
        }
    }
    return ids;
}

//! Set what `ini` has on `config`; a wrong value is told and left as it was
void apply(const Ini& ini, const std::string& name, Config& config,
           std::vector<std::string>* problems)
{
    const auto problem = [&](const std::string& what) {
        if (problems) {
            problems->push_back(name + ": " + what);
        }
    };

    if (const auto value = ini.get("display", "scale")) {
        if (const auto scale = parse_scale(*value)) {
            config.scale = *scale;
        } else {
            problem("[display] scale must be a number above 0 and up to 16");
        }
    }
    if (const auto value = ini.get("theme", "font")) {
        if (valid_font(*value)) {
            config.font = *value;
        } else {
            problem("[theme] font must be the name of a font family");
        }
    }
    if (const auto value = ini.get("theme", "font_size")) {
        if (const auto size = parse_font_size(*value)) {
            config.font_size = *size;
        } else {
            problem("[theme] font_size must be a number from 4 to 96");
        }
    }
    if (const auto value = ini.get("theme", "font_style")) {
        if (valid_font_style(*value)) {
            config.font_style = *value;
        } else {
            problem("[theme] font_style must be the name of a style");
        }
    }
    const std::pair<XftOption, std::string*> xft[] = {
            {XftOption::Antialias, &config.xft_antialias},
            {XftOption::Hinting, &config.xft_hinting},
            {XftOption::Rgba, &config.xft_rgba}};
    for (const auto& [option, target] : xft) {
        if (const auto value = ini.get("xft", xft_key(option))) {
            if (valid_xft(option, *value)) {
                *target = *value;
            } else {
                problem((std::string("[xft] ") + xft_key(option) +
                         " is not one of the values of the option"));
            }
        }
    }
    if (const auto value = ini.get("theme", "style")) {
        if (lower(std::string(trim(*value))) == "auto") {
            config.style_auto = true;
        } else if (variant_from_name(*value, config.style)) {
            config.style_auto = false;
        } else {
            problem("[theme] style must be dark, light or auto");
        }
    }
    const std::pair<const char*, int*> light_times[] = {
            {"light_from", &config.light_from}, {"light_to", &config.light_to}};
    for (const auto& [key, target] : light_times) {
        if (const auto value = ini.get("theme", key)) {
            if (!parse_day_time(*value, *target)) {
                problem(std::string("[theme] ") + key +
                        " must be a time like 07:30");
            }
        }
    }
    const std::pair<const char*, Look*> looks[] = {
            {"panel", &config.panel_style},
            {"dock", &config.dock_style},
            {"lock", &config.lock_style},
            {"launcher", &config.launcher_style}};
    for (const auto& [section, target] : looks) {
        if (const auto value = ini.get(section, "style")) {
            if (!look_from_name(std::string(trim(*value)), *target)) {
                problem((std::string("[") + section +
                         "] style must be auto, light or dark"));
            }
        }
    }
    if (const auto value = ini.get("wallpaper", "file")) {
        if (valid_wallpaper_file(std::string(trim(*value)))) {
            config.wallpaper_file = std::string(trim(*value));
            config.wallpaper_set = true;
        } else {
            problem("[wallpaper] file must be an absolute path or start with "
                    "~/");
        }
    }
    if (const auto value = ini.get("wallpaper", "mode")) {
        if (valid_wallpaper_mode(*value)) {
            config.wallpaper_mode = *value == "fill" ? "" : *value;
        } else {
            problem("[wallpaper] mode must be fill, center or tile");
        }
    }
    if (const auto value = ini.get("commands", "reboot"); value) {
        if (value->empty()) {
            problem("[commands] reboot must be a command");
        } else {
            config.reboot_command = *value;
        }
    }
    if (const auto value = ini.get("commands", "poweroff"); value) {
        if (value->empty()) {
            problem("[commands] poweroff must be a command");
        } else {
            config.poweroff_command = *value;
        }
    }
    // an empty one is a choice: no item in the main menu
    if (const auto value = ini.get("commands", "suspend"); value) {
        config.suspend_command = *value;
    }
    if (const auto value = ini.get("commands", "hibernate"); value) {
        config.hibernate_command = *value;
    }
    if (const auto value = ini.get("commands", "lock"); value) {
        if (value->empty()) {
            problem("[commands] lock must be a command");
        } else {
            config.lock_command = *value;
        }
    }
    if (const auto value = ini.get("lock", "auth")) {
        if (*value == "auto" || *value == "pam" || *value == "checker" ||
            *value == "pwcheck") {
            config.lock_auth = *value;
        } else {
            problem("[lock] auth must be auto, pam, checker or pwcheck");
        }
    }
    if (const auto value = ini.get("lock", "delay")) {
        if (!parse_lock_delay(*value, config.lock_delay_minutes)) {
            problem("[lock] delay must be 0, 1, 2, 5, 10, 30 or never");
        }
    }
    if (const auto value = ini.get("display", "off_after")) {
        if (!parse_display_off(*value, config.display_off_minutes)) {
            problem("[display] off_after must be 5, 10, 15, 30, 60 or never");
        }
    }
    if (const auto value = ini.get("display", "dpms")) {
        if (valid_dpms_choice(*value)) {
            config.display_dpms = *value == "yes";
        } else {
            problem("[display] dpms must be yes or no");
        }
    }
    if (const auto value = ini.get("lock", "before_sleep")) {
        if (*value == "yes" || *value == "no") {
            config.lock_before_sleep = *value == "yes";
        } else {
            problem("[lock] before_sleep must be yes or no");
        }
    }
    if (const auto value = ini.get("lock", "pam_service")) {
        if (valid_pam_service(*value)) {
            config.lock_pam_service = *value;
        } else {
            problem("[lock] pam_service must be a name without blanks and "
                    "slashes");
        }
    }
    for (const auto& [key, target] :
         {std::pair<const char*, std::string*>{"checker", &config.lock_checker},
          {"pwcheck", &config.lock_pwcheck}}) {
        if (const auto value = ini.get("lock", key)) {
            if (valid_program_path(*value)) {
                *target = *value;
            } else {
                problem((std::string("[lock] ") + key +
                         " must be a path of a program"));
            }
        }
    }
    if (const auto value = ini.get("commands", "terminal")) {
        auto terminal = xdg::split_exec(*value);
        if (terminal.empty()) {
            problem("[commands] terminal must be a program with arguments");
        } else {
            config.terminal = std::move(terminal);
            config.terminal_line = *value;
        }
    }
    if (const auto value = ini.get("panel", "clock_format")) {
        if (valid_clock_format(*value)) {
            config.clock_format = *value;
        } else {
            problem("[panel] clock_format must be a text without control "
                    "characters");
        }
    }
    if (const auto value = ini.get("theme", "xsettings")) {
        if (*value == "yes" || *value == "no") {
            config.xsettings = *value == "yes";
        } else {
            problem("[theme] xsettings must be yes or no");
        }
    }
    // an empty name is the default one: the programs always get a theme
    for (const auto& [key, member] :
         {std::pair<const char*, std::string Config::*>{"gtk_theme",
                                                        &Config::gtk_theme},
          {"gtk_theme_dark", &Config::gtk_theme_dark}}) {
        if (const auto value = ini.get("theme", key)) {
            if (value->empty()) {
                config.*member = Config().*member;
            } else if (valid_gtk_theme(*value)) {
                config.*member = *value;
            } else {
                problem(std::string("[theme] ") + key +
                        " must be the name of a GTK theme, without a slash");
            }
        }
    }
    if (const auto value = ini.get("theme", "cursor_theme")) {
        if (value->empty()) {
            config.cursor_theme.clear();
        } else if (valid_cursor_theme(*value)) {
            config.cursor_theme = *value;
        } else {
            problem("[theme] cursor_theme must be the name of a theme of "
                    "cursors, without a slash");
        }
    }
    if (const auto value = ini.get("theme", "cursor_size")) {
        const std::string text(trim(*value));
        char* end = nullptr;
        const long size = strtol(text.c_str(), &end, 10);
        if (!text.empty() && *end == '\0' && size >= 0 &&
            size <= max_cursor_size) {
            config.cursor_size = static_cast<int>(size);
        } else {
            problem("[theme] cursor_size must be a whole number of pixels, "
                    "0 to " +
                    std::to_string(max_cursor_size));
        }
    }
    if (const auto value = ini.get("session", "autostart")) {
        if (*value == "yes" || *value == "no") {
            config.session_autostart = *value == "yes";
        } else {
            problem("[session] autostart must be yes or no");
        }
    }
    if (const auto value = ini.get("session", "confirm")) {
        if (*value == "yes" || *value == "no") {
            config.session_confirm = *value == "yes";
        } else {
            problem("[session] confirm must be yes or no");
        }
    }
    using Text = std::string Config::*; // a text member of the settings
    struct KeyboardKey {
        const char* key;
        Text target;
        size_t most; //!< the items of the list, at most
        const char* what;
    };
    static const KeyboardKey keyboard_keys[] = {
            {"layout", &Config::keyboard_layout, max_keyboard_layouts,
             "[keyboard] layout must be names of XKB with commas between "
             "them, four at most"},
            {"variant", &Config::keyboard_variant, max_keyboard_layouts,
             "[keyboard] variant must be names of XKB with commas between "
             "them, four at most"},
            {"options", &Config::keyboard_options, SIZE_MAX,
             "[keyboard] options must be names of XKB with commas between "
             "them"}};
    for (const KeyboardKey& item : keyboard_keys) {
        if (const auto value = ini.get("keyboard", item.key)) {
            const auto items = static_cast<size_t>(std::count(
                                       value->begin(), value->end(), ',')) +
                               1;
            if (valid_keyboard_list(*value) && items <= item.most) {
                config.*item.target = *value;
            } else {
                problem(item.what);
            }
        }
    }
    if (const auto value = ini.get("keyboard", "indicator")) {
        if (*value == "yes" || *value == "no") {
            config.keyboard_indicator = *value == "yes";
        } else {
            problem("[keyboard] indicator must be yes or no");
        }
    }
    if (const auto value = ini.get("panel", "clock_position")) {
        if (*value == "left") {
            config.clock_position = ClockPosition::Left;
        } else if (*value == "center") {
            config.clock_position = ClockPosition::Center;
        } else if (*value == "right") {
            config.clock_position = ClockPosition::Right;
        } else {
            problem("[panel] clock_position must be left, center or right");
        }
    }
    if (const auto value = ini.get("panel", "week_start")) {
        if (*value == "monday") {
            config.week_start = WeekStart::Monday;
        } else if (*value == "sunday") {
            config.week_start = WeekStart::Sunday;
        } else {
            problem("[panel] week_start must be monday or sunday");
        }
    }
    if (const auto value = ini.get("panel", "notifications")) {
        if (*value == "auto") {
            config.notification_count = NotificationCount::Auto;
        } else if (*value == "always") {
            config.notification_count = NotificationCount::Shown;
        } else if (*value == "never") {
            config.notification_count = NotificationCount::Hidden;
        } else {
            problem("[panel] notifications must be auto, always or never");
        }
    }
    if (const auto value = ini.get("panel", "order")) {
        config.panel_order.clear();
        for (const std::string& item : split(*value, ';', true)) {
            const std::string id(trim(item));
            if (valid_plugin_id(id)) {
                config.panel_order.push_back(id);
            } else if (!id.empty()) {
                problem("[panel] order has a wrong id of a plugin: " + id);
            }
        }
    }
    if (const auto value = ini.get("panel", "applications_menu")) {
        if (*value == "yes" || *value == "no") {
            config.applications_menu = *value == "yes";
        } else {
            problem("[panel] applications_menu must be yes or no");
        }
    }
    if (const auto value = ini.get("panel", "system_tray")) {
        if (*value == "yes" || *value == "no") {
            config.system_tray = *value == "yes";
        } else {
            problem("[panel] system_tray must be yes or no");
        }
    }
    const auto read_monitor = [&](const char* key, std::string& target,
                                  const char* what) {
        if (const auto value = ini.get("monitors", key)) {
            const std::string spec(trim(*value));
            if (valid_monitor_spec(spec)) {
                target = spec.empty() ? "auto" : spec;
            } else {
                problem(what);
            }
        }
    };
    read_monitor("primary", config.monitor_primary,
                 "[monitors] primary must be auto, a number or the name of an "
                 "output");
    read_monitor("secondary", config.monitor_secondary,
                 "[monitors] secondary must be auto, a number or the name of "
                 "an output");
    if (const auto value = ini.get("monitors", "placement")) {
        if (const auto placement = parse_placement(*value)) {
            config.monitor_placement = *placement;
        } else {
            problem("[monitors] placement must be keep, right, left, above or "
                    "below");
        }
    }
    if (const auto value = ini.get("dock", "mode")) {
        if (const auto mode = parse_dock_mode(*value)) {
            config.dock_mode = *mode;
        } else {
            problem("[dock] mode must be autohide, on or off");
        }
    }
    if (const auto value = ini.get("dock", "bar")) {
        if (const auto bar = parse_dock_bar(*value)) {
            config.dock_bar = *bar;
        } else {
            problem("[dock] bar must be full, half or none");
        }
    }
    if (const auto value = ini.get("dock", "show_desktop")) {
        if (*value == "yes" || *value == "no") {
            config.dock_show_desktop = *value == "yes";
        } else {
            problem("[dock] show_desktop must be yes or no");
        }
    }
    if (const auto value = ini.get("dock", "click_active")) {
        if (const auto click = parse_dock_click(*value)) {
            config.dock_click = *click;
        } else {
            problem("[dock] click_active must be minimize or focus");
        }
    }
    if (const auto value = ini.get("desktop", "hot_corner")) {
        const std::string action = lower(trim(*value));
        if (action == "off" || action == "none") {
            config.hot_corner.clear();
        } else if (valid_hot_corner_choice(action)) {
            config.hot_corner = action;
        } else {
            problem("[desktop] hot_corner must be off or show-desktop");
        }
    }
    if (const auto value = ini.get("dock", "favorites")) {
        config.favorites = split_ids(*value);
    }
    constexpr std::string_view plugin_prefix = "plugin.";
    for (const std::string& section : ini.sections()) {
        if (section.compare(0, plugin_prefix.size(), plugin_prefix) != 0) {
            for (const auto& [key, value] : ini.items(section)) {
                config.raw[{section, key}] = value;
            }
            continue;
        }
        const std::string id = section.substr(plugin_prefix.size());
        if (!valid_plugin_id(id)) {
            problem("[" + section +
                    "] is not the section of a plugin: the id "
                    "has lowercase letters, digits, - and _");
            continue;
        }
        PluginConfig& plugin = config.plugins[id];
        for (const auto& [key, value] : ini.items(section)) {
            if (key != "enabled") {
                plugin.values[key] = value;
            } else if (value == "yes" || value == "no") {
                plugin.enabled = value == "yes";
            } else {
                problem("[" + section + "] enabled must be yes or no");
            }
        }
    }
}

} // namespace

std::set<PowerAction> named_power_commands(const Config& config)
{
    const auto written = [&config](const char* key) {
        const auto it = config.raw.find({"commands", key});
        return it != config.raw.end() && !it->second.empty();
    };
    const Config defaults;
    std::set<PowerAction> rv;
    if (written("reboot") || config.reboot_command != defaults.reboot_command) {
        rv.insert(PowerAction::Reboot);
    }
    if (written("poweroff") ||
        config.poweroff_command != defaults.poweroff_command) {
        rv.insert(PowerAction::PowerOff);
    }
    // an empty one is a choice too: no item
    if (config.suspend_command) {
        rv.insert(PowerAction::Suspend);
    }
    if (config.hibernate_command) {
        rv.insert(PowerAction::Hibernate);
    }
    return rv;
}

Config parse_config(const std::vector<ConfigSource>& sources,
                    std::vector<std::string>* problems)
{
    Config config;
    for (const ConfigSource& source : sources) {
        Ini ini;
        std::vector<std::string> lines;
        ini.parse(source.text, &lines);
        if (problems) {
            for (const std::string& line : lines) {
                problems->push_back(source.name + ":" + line);
            }
        }
        apply(ini, source.name, config, problems);
    }
    if (config.light_from == config.light_to) {
        // the same time would make a day of no length (or of 24 hours)
        if (problems) {
            problems->emplace_back(
                    "[theme] light_from and light_to must differ, the "
                    "defaults are used");
        }
        config.light_from = Config().light_from;
        config.light_to = Config().light_to;
    }
    if (config.style_auto) {
        config.style = style_at(config, local_minutes());
    }
    return config;
}

Config load_config(const std::vector<std::string>& files,
                   std::vector<std::string>* problems)
{
    std::vector<ConfigSource> sources;
    for (const std::string& file : files) {
        if (auto text = read_file(file)) {
            sources.push_back({file, std::move(*text)});
        }
    }
    return parse_config(sources, problems);
}

bool restart_settings_differ(const Config& current, const Config& loaded)
{
    return loaded.scale != current.scale || loaded.font != current.font ||
           loaded.font_size != current.font_size ||
           loaded.font_style != current.font_style;
}

Config reloaded_config(const Config& current, Config loaded)
{
    loaded.scale = current.scale;
    loaded.font = current.font;
    loaded.font_size = current.font_size;
    loaded.font_style = current.font_style;
    return loaded;
}

namespace {

bool fail(std::string* error, const std::string& what)
{
    if (error) {
        *error = what + ": " + strerror(errno);
    }
    return false;
}

//! Whether a name or a value can be written to a line of the file
bool writable(const IniValue& v)
{
    const auto plain = [](const std::string& text) {
        return text.find_first_of("\r\n") == std::string::npos;
    };
    return plain(v.section) && v.section.find(']') == std::string::npos &&
           !v.key.empty() && plain(v.key) &&
           v.key.find('=') == std::string::npos && plain(v.value);
}

} // namespace

bool save_favorites(const std::string& file,
                    const std::vector<std::string>& favorites,
                    std::string* error)
{
    std::string list;
    for (const std::string& id : favorites) {
        // the characters that would end the value or the list
        if (id.empty() || id.find_first_of(";\r\n") != std::string::npos) {
            if (error) {
                *error = "wrong id of an application: " + id;
            }
            return false;
        }
        list += (list.empty() ? "" : ";") + id;
    }
    return save_values(file, {{"dock", "favorites", list}}, error);
}

bool save_values(const std::string& file, const std::vector<IniValue>& values,
                 std::string* error)
{
    for (const IniValue& v : values) {
        if (!writable(v)) {
            if (error) {
                *error = "wrong setting [" + v.section + "] " + v.key;
            }
            return false;
        }
    }

    Ini ini;
    ini.parse(read_file(file).value_or(""));
    for (const IniValue& v : values) {
        if (v.remove) {
            ini.erase(v.section, v.key);
        } else {
            ini.set(v.section, v.key, v.value);
        }
    }

    // the directory of a new file; its parent is the one of the session
    const auto slash = file.rfind('/');
    if (slash != std::string::npos && slash > 0 &&
        mkdir(file.substr(0, slash).c_str(), 0777) != 0 && errno != EEXIST) {
        return fail(error, "can't make the directory of " + file);
    }

    // a symbolic link is followed, so the file it points to is the one that
    // changes, and a file keeps its permissions
    std::string target = file;
    mode_t mode = 0666;
    char* real = realpath(file.c_str(), nullptr);
    if (real != nullptr) {
        target = real;
        free(real);
        struct stat info;
        if (stat(target.c_str(), &info) == 0) {
            mode = info.st_mode & 07777;
        }
    }

    const std::string temporary =
            target + "." + std::to_string(getpid()) + ".tmp";
    FILE* out = fopen(temporary.c_str(), "w");
    if (out == nullptr) {
        return fail(error, "can't write " + temporary);
    }
    const std::string text =
            "# tiny-shell configuration, written by tiny-shell: a comment is "
            "not kept\n\n" +
            ini.dump();
    // fclose writes what is buffered; fsync makes the data safe before the
    // rename shows them as the file
    const bool written =
            fwrite(text.data(), 1, text.size(), out) == text.size() &&
            fflush(out) == 0 && fchmod(fileno(out), mode) == 0 &&
            fsync(fileno(out)) == 0;
    if (fclose(out) != 0 || !written) {
        const int saved = errno;
        std::remove(temporary.c_str());
        errno = saved;
        return fail(error, "can't write " + temporary);
    }
    if (std::rename(temporary.c_str(), target.c_str()) != 0) {
        const int saved = errno;
        std::remove(temporary.c_str());
        errno = saved;
        return fail(error, "can't replace " + target);
    }
    return true;
}

} // namespace tiny::wm
