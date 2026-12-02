#include "app/command_page.h"

#include <iterator>
#include <optional>
#include <string>

#include "text.h"
#include "wm/power.h"

namespace tiny::app {

namespace {

using Values = SettingsForm::Values;
using Text = std::string Values::*; // a text member of the values

//! A row of the page and where its value is in the values of the form
struct Row {
    const char* key;
    const char* label;
    Text value;
    bool item; //!< the choice whether the item can be in the menu
    const char* note;
};

constexpr const char* automatic_note =
        "Empty: logind, else the command of the system.";
constexpr const char* item_note = "Hidden takes the item off the main menu.";

const Row rows[] = {
        {"lock", "Lock Screen", &Values::lock_command, false,
         "Super + L and the menu; empty is tiny-lock."},
        {"reboot", "Restart", &Values::reboot_command, false, automatic_note},
        {"poweroff", "Shutdown", &Values::poweroff_command, false,
         automatic_note},
        {"suspend_item", "Suspend item", &Values::suspend_item, true,
         item_note},
        {"suspend", "Suspend", &Values::suspend_command, false, automatic_note},
        {"hibernate_item", "Hibernate item", &Values::hibernate_item, true,
         item_note},
        {"hibernate", "Hibernate", &Values::hibernate_command, false,
         automatic_note}};

//! The value of the key in the file: nothing when the key is not there, ""
//! for an item that is hidden
std::optional<std::string> file_value(const std::string& item,
                                      const std::string& command)
{
    if (item == "off") {
        return "";
    }
    std::string text(trim(command));
    if (text.empty()) {
        return std::nullopt;
    }
    return text;
}

//! The place of the row with the key, the number of the rows when it is none
size_t row_of(const std::string& key)
{
    size_t i = 0;
    while (i < std::size(rows) && key != rows[i].key) {
        ++i;
    }
    return i;
}

//! What an empty command stands for when no file of the system has it
std::string automatic_text(const std::string& key)
{
    return key == "lock" ? "tiny-lock" : "Automatic";
}

void add_change(std::vector<wm::IniValue>& changes, const char* key,
                const std::optional<std::string>& before,
                const std::optional<std::string>& after)
{
    if (before != after) {
        changes.push_back({"commands", key, after.value_or(""), !after});
    }
}

} // namespace

SettingsForm::PluginRow command_page(const Values& values)
{
    SettingsForm::PluginRow page;
    page.name = "Commands of the main menu";
    for (const Row& row : rows) {
        plugin::SettingSpec spec;
        spec.key = row.key;
        spec.label = row.label;
        spec.note = row.note;
        if (row.item) {
            spec.type = plugin::SettingType::Choice;
            spec.choices = {{"", "Automatic"}, {"off", "Hidden"}};
        } else {
            spec.type = plugin::SettingType::Text;
            // what an empty command stands for
            spec.fallback = automatic_text(spec.key);
        }
        page.specs.push_back(std::move(spec));
        page.values.push_back(values.*row.value);
    }
    return page;
}

void read_command_page(const SettingsForm::PluginRow& page, Values& values)
{
    size_t i = 0;
    for (const Row& row : rows) {
        if (i < page.values.size()) {
            values.*row.value = page.values[i];
        }
        ++i;
    }
}

void command_edited(SettingsForm::PluginRow& page, size_t row)
{
    if (row >= page.specs.size() || row >= page.values.size() ||
        trim(page.values[row]).empty()) {
        return;
    }
    const size_t item = row_of(page.specs[row].key + "_item");
    if (item < page.values.size()) {
        page.values[item].clear();
    }
}

void set_system_commands(SettingsForm::PluginRow& page, const Values& system)
{
    for (size_t i = 0; i < std::size(rows) && i < page.specs.size(); ++i) {
        plugin::SettingSpec& spec = page.specs[i];
        const std::string& value = system.*rows[i].value;
        if (rows[i].item) {
            spec.choices.front().label =
                    value == "off" ? "System file: hidden" : "Automatic";
            continue;
        }
        const size_t item = row_of(spec.key + "_item");
        if (item < std::size(rows) && system.*rows[item].value == "off") {
            spec.fallback = "Hidden (system file)";
        } else if (!value.empty()) {
            spec.fallback = value + " (system file)";
        } else {
            spec.fallback = automatic_text(spec.key);
        }
    }
}

size_t commands_set(const SettingsForm::PluginRow& page)
{
    Values values;
    read_command_page(page, values);
    size_t count = 0;
    for (const auto& value :
         {file_value("", values.lock_command),
          file_value("", values.reboot_command),
          file_value("", values.poweroff_command),
          file_value(values.suspend_item, values.suspend_command),
          file_value(values.hibernate_item, values.hibernate_command)}) {
        if (value) {
            ++count;
        }
    }
    return count;
}

Values with_commands(Values values, const wm::Config& config)
{
    const auto written = config.raw.find({"commands", "lock"});
    const wm::Config defaults;
    if ((written != config.raw.end() && !written->second.empty()) ||
        config.lock_command != defaults.lock_command) {
        values.lock_command = config.lock_command;
    }
    const auto named = wm::named_power_commands(config);
    if (named.count(wm::PowerAction::Reboot) > 0) {
        values.reboot_command = config.reboot_command;
    }
    if (named.count(wm::PowerAction::PowerOff) > 0) {
        values.poweroff_command = config.poweroff_command;
    }
    if (config.suspend_command) {
        values.suspend_command = *config.suspend_command;
        values.suspend_item = config.suspend_command->empty() ? "off" : "";
    }
    if (config.hibernate_command) {
        values.hibernate_command = *config.hibernate_command;
        values.hibernate_item = config.hibernate_command->empty() ? "off" : "";
    }
    return values;
}

std::vector<wm::IniValue> command_changes(const Values& before,
                                          const Values& after)
{
    std::vector<wm::IniValue> changes;
    add_change(changes, "lock", file_value("", before.lock_command),
               file_value("", after.lock_command));
    add_change(changes, "reboot", file_value("", before.reboot_command),
               file_value("", after.reboot_command));
    add_change(changes, "poweroff", file_value("", before.poweroff_command),
               file_value("", after.poweroff_command));
    add_change(changes, "suspend",
               file_value(before.suspend_item, before.suspend_command),
               file_value(after.suspend_item, after.suspend_command));
    add_change(changes, "hibernate",
               file_value(before.hibernate_item, before.hibernate_command),
               file_value(after.hibernate_item, after.hibernate_command));
    return changes;
}

} // namespace tiny::app
