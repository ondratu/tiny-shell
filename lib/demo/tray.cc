#include "demo/tray.h"

#include <string>

namespace tiny::demo {

namespace {

std::string check_kind(const Args& args)
{
    const std::string kind = args.get("kind", "sni");
    return kind == "sni" || kind == "xembed" ? "" : "kind is sni or xembed";
}

bool wants_xembed(const Args& args)
{
    return args.get("kind", "sni") == "xembed";
}

} // namespace

void Tray::add_commands(Registry& registry)
{
    const Param kind = {"kind",
                        "sni (StatusNotifierItem, default) or xembed (System "
                        "Tray Protocol)",
                        false, true};
    registry.add({"tray add",
                  "Add a status icon with a menu",
                  {kind},
                  [this](const Args& args, const Done& done) {
                      if (wants_xembed(args)) {
                          xembed.add(done);
                      } else {
                          sni.add(done);
                      }
                  },
                  check_kind});
    registry.add({"tray remove",
                  "Remove the status icon",
                  {kind},
                  [this](const Args& args, const Done& done) {
                      if (wants_xembed(args)) {
                          xembed.remove(done);
                      } else {
                          sni.remove(done);
                      }
                  },
                  check_kind});
}

} // namespace tiny::demo
