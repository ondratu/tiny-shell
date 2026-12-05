#include "helpers.h"

#include "demo/theme_commands.h"
#include "theme.h"

using namespace tiny::demo;

TEST(DemoThemeTest, the_variant_is_changed_and_the_windows_are_told)
{
    int repainted = 0;
    Registry registry;
    add_theme_commands(registry, [&repainted] { ++repainted; });
    Result result = Result::fail("none");
    const auto keep = [&result](const Result& done) { result = done; };
    registry.run("theme set light", keep);
    EXPECT_EQ(result.outcome, Outcome::Manual); // only a person can see it
    EXPECT_EQ(result.data.dump(), R"({"variant":"light"})");
    EXPECT_EQ(tiny::theme.get_variant(), tiny::Variant::Light);
    registry.run("theme set variant=Dark", keep);
    EXPECT_EQ(tiny::theme.get_variant(), tiny::Variant::Dark);
    EXPECT_EQ(repainted, 2);
    registry.run("theme set pink", keep);
    EXPECT_EQ(result.outcome, Outcome::Error);
    EXPECT_EQ(repainted, 2);
}
