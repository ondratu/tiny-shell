#pragma once

#include "demo/registry.h"
#include "demo/session_bus.h"
#include "demo/status_item.h"
#include "demo/xembed_icon.h"
#include "timers.h"

namespace tiny::demo {

//! `tray add` and `tray remove`: one status icon of every kind, `sni`
//! (StatusNotifierItem, the default) and `xembed` (System Tray Protocol)
class Tray {
  public:
    //! The bus and the timers must live longer; `connect` makes the
    //! connections of the icons
    Tray(SessionBus& bus, const SessionBus::Connect& connect,
         tiny::Timers& timers, const Emit& emit):
        sni(bus, connect, timers, emit), xembed(timers, emit)
    {}

    void add_commands(Registry& registry);

    bool has_sni() const { return sni.active(); }
    bool has_xembed() const { return xembed.active(); }

  private:
    StatusItem sni;
    XEmbedIcon xembed;
};

} // namespace tiny::demo
