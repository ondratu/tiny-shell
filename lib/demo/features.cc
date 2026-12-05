#include "demo/features.h"

#include "dbus/connect.h"
#include "demo/core_commands.h"
#include "demo/theme_commands.h"
#include "demo/wm_info.h"

namespace tiny::demo {

Features::Features(::Display* display, const BusConnect& connect):
    loop(display),
    session([this, connect](std::string& why) {
        if (connect) {
            return connect(loop.get_timers(), loop.get_watches(), why);
        }
        return tiny::dbus::connect(tiny::dbus::BusType::Session,
                                   loop.get_timers(), loop.get_watches(), &why);
    }),
    notifications(session, loop.get_timers(), emitter()),
    inhibit(session, loop.get_timers(), emitter()),
    dialogs(loop, emitter())
{
    add_core_commands(registry, loop.get_timers());
    add_wm_commands(registry);
    notifications.add_commands(registry);
    inhibit.add_commands(registry);
    dialogs.add_commands(registry);
    add_theme_commands(registry, [this] {
        if (repaint) {
            repaint();
        }
    });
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
