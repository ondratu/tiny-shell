#include "demo/features.h"

#include <optional>

#include "dbus/connect.h"
#include "demo/command.h"
#include "demo/core_commands.h"
#include "demo/theme_commands.h"
#include "demo/wm_info.h"
#include "theme.h"

namespace tiny::demo {

Features::Features(::Display* display, const BusConnect& connect):
    loop(display),
    session(connector(connect)),
    notifications(session, loop.get_timers(), emitter()),
    inhibit(session, loop.get_timers(), emitter()),
    dialogs(loop, emitter()),
    tray(session, connector(connect), loop.get_timers(), emitter())
{
    add_core_commands(registry, loop.get_timers());
    add_wm_commands(registry);
    notifications.add_commands(registry);
    inhibit.add_commands(registry);
    dialogs.add_commands(registry);
    tray.add_commands(registry);
    add_theme_commands(registry, [this] {
        if (repaint) {
            repaint();
        }
    });
}

std::vector<Row> Features::rows()
{
    return {{"Notification",
             {{"Send", "notify send 'Hello from tiny-demo' "
                       "body='A test notification' actions=ok:OK"},
              {"Close", "notify close"},
              {"Capabilities", "notify caps"}},
             std::nullopt,
             "notification.",
             ""},
            {"Inhibit idle",
             {},
             Row::Toggle{"inhibit on", "inhibit off",
                         [this] { return inhibit.active(); }},
             "inhibit.",
             ""},
            {"Tray icon (SNI)",
             {},
             Row::Toggle{"tray add sni", "tray remove sni",
                         [this] { return tray.has_sni(); }},
             "tray.",
             R"("kind":"sni")"},
            {"Tray icon (XEmbed)",
             {},
             Row::Toggle{"tray add xembed", "tray remove xembed",
                         [this] { return tray.has_xembed(); }},
             "tray.",
             R"("kind":"xembed")"},
            {"Dialog",
             {{"Modal", "dialog open modal modal=1"},
              {"Not modal", "dialog open plain modal=0"}},
             std::nullopt,
             "dialog.",
             ""},
            {"Light theme",
             {},
             Row::Toggle{"theme set light", "theme set dark",
                         [] {
                             return tiny::theme.get_variant() ==
                                    tiny::Variant::Light;
                         }},
             "",
             ""},
            {"Window manager", {{"Info", "wm info"}}, std::nullopt, "", ""}};
}

void Features::click(const std::string& command,
                     const std::function<void(const std::string&)>& print,
                     const Done& done) const
{
    std::string name = command;
    std::vector<Statement> statements;
    std::string error;
    if (parse_script(command, statements, error) && statements.size() == 1) {
        const auto invocation = registry.resolve(statements.front(), error);
        if (invocation) {
            name = invocation->command->name;
        }
    }
    registry.run(command, [print, name, done](const Result& result) {
        print(reply_line(name, result));
        done(result);
    });
}

SessionBus::Connect Features::connector(const BusConnect& connect)
{
    return [this, connect](std::string& why) {
        if (connect) {
            return connect(loop.get_timers(), loop.get_watches(), why);
        }
        return tiny::dbus::connect(tiny::dbus::BusType::Session,
                                   loop.get_timers(), loop.get_watches(), &why);
    };
}

Emit Features::emitter()
{
    return [this](const std::string& event, const Json& data) {
        if (on_event) {
            on_event(event, data);
        }
    };
}

} // namespace tiny::demo
