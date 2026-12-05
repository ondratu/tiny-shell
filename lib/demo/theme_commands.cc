#include "demo/theme_commands.h"

#include <string>
#include <utility>

#include "theme.h"

namespace tiny::demo {

void add_theme_commands(Registry& registry, std::function<void()> repaint)
{
    registry.add(
            {"theme set",
             "Change the variant of the theme of tiny-demo",
             {{"variant", "light or dark", true, true}},
             [repaint = std::move(repaint)](const Args& args,
                                            const Done& done) {
                 tiny::Variant variant = tiny::Variant::Dark;
                 tiny::variant_from_name(args.get("variant"), variant);
                 tiny::theme.set_variant(variant);
                 repaint();
                 done(Result::manual(
                         "see that the windows have the colors of the variant",
                         Json::object().set("variant",
                                            tiny::variant_name(variant))));
             },
             [](const Args& args) {
                 tiny::Variant variant = tiny::Variant::Dark;
                 return tiny::variant_from_name(args.get("variant"), variant)
                                ? ""
                                : "variant is light or dark";
             }});
}

} // namespace tiny::demo
