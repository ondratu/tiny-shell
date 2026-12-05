#include "demo/tray.h"

#include <string>

namespace tiny::demo {

namespace {

std::string check_kind(const Args& args)
{
    return args.get("kind", "sni") == "sni" ? "" : "kind is sni";
}

} // namespace

void Tray::add_commands(Registry& registry)
{
    const Param kind = {"kind", "sni (StatusNotifierItem)", false, true};
    registry.add({"tray add",
                  "Add a status icon with a menu",
                  {kind},
                  [this](const Args&, const Done& done) { sni.add(done); },
                  check_kind});
    registry.add({"tray remove",
                  "Remove the status icon",
                  {kind},
                  [this](const Args&, const Done& done) { sni.remove(done); },
                  check_kind});
}

} // namespace tiny::demo
