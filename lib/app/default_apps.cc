#include "app/default_apps.h"

#include <algorithm>
#include <utility>

namespace tiny::app {

namespace {

const xdg::Application*
find_application(const std::vector<xdg::Application>& installed,
                 const std::string& id)
{
    const auto it = std::find_if(installed.begin(), installed.end(),
                                 [&](const auto& app) { return app.id == id; });
    return it == installed.end() ? nullptr : &*it;
}

} // namespace

SettingsForm::Values
with_default_applications(SettingsForm::Values values,
                          const std::vector<std::string>& association_files,
                          const std::vector<xdg::Application>& installed)
{
    for (const auto& kind : default_kind_rows) {
        values.*kind.value = xdg::default_application(
                association_files, installed,
                xdg::default_kind_types(kind.kind).front());
    }
    return values;
}

std::vector<SettingsForm::AppOption>
application_options(const DefaultKindRow& kind,
                    const std::vector<xdg::Application>& installed,
                    const std::string& current)
{
    std::vector<SettingsForm::AppOption> options;
    for (const xdg::Application* app : xdg::applications_for(
                 installed, xdg::default_kind_types(kind.kind).front())) {
        if (app->entry.visible()) {
            options.emplace_back(app->id, app->entry.name);
        }
    }
    const bool listed =
            std::any_of(options.begin(), options.end(),
                        [&](const auto& o) { return o.first == current; });
    const xdg::Application* app = find_application(installed, current);
    if (!current.empty() && !listed && app != nullptr) {
        options.emplace_back(
                current, app->entry.name.empty() ? current : app->entry.name);
    }
    return options;
}

bool save_default_applications(const SettingsForm::Values& initial,
                               const SettingsForm::Values& chosen,
                               const std::vector<xdg::Application>& installed,
                               const std::string& program, std::string& why)
{
    for (const auto& kind : default_kind_rows) {
        const std::string& id = chosen.*kind.value;
        if (id == initial.*kind.value || id.empty()) {
            continue;
        }
        const xdg::Application* app = find_application(installed, id);
        if (app == nullptr) {
            why = id + " is not installed.";
            return false;
        }
        if (!xdg::set_default_application(*app, kind.kind, program, &why)) {
            return false;
        }
    }
    return true;
}

} // namespace tiny::app
