#include <gtest/gtest.h>

#include "demo/registry.h"

using tiny::demo::Args;
using tiny::demo::Done;
using tiny::demo::Json;
using tiny::demo::Outcome;
using tiny::demo::Registry;
using tiny::demo::Result;

namespace {

//! A registry with commands that answer with their arguments
Registry echo()
{
    Registry registry;
    const auto answer = [](const std::string& who) {
        return [who](const Args& args, const Done& done) {
            done(Result::ok(Json::object()
                                    .set("who", who)
                                    .set("name", args.get("name", "-"))
                                    .set("kind", args.get("kind", "-"))));
        };
    };
    registry.add({"tray", "short", {}, answer("tray")});
    registry.add({"tray add",
                  "Add an icon",
                  {{"name", "its name", false, true},
                   {"kind", "sni or xembed", true, false}},
                  answer("tray add")});
    return registry;
}

Result run(const Registry& registry, const std::string& command)
{
    Result rv = Result::fail("no result");
    registry.run(command, [&rv](const Result& result) { rv = result; });
    return rv;
}

} // namespace

TEST(RegistryTest, the_longest_name_wins_and_words_fill_the_positionals)
{
    const Registry registry = echo();
    EXPECT_EQ(run(registry, "tray").data.dump(),
              R"({"who":"tray","name":"-","kind":"-"})");
    EXPECT_EQ(run(registry, "tray add a kind=sni").data.dump(),
              R"({"who":"tray add","name":"a","kind":"sni"})");
    EXPECT_EQ(run(registry, "tray add kind=sni name=b").data.dump(),
              R"({"who":"tray add","name":"b","kind":"sni"})");
}

TEST(RegistryTest, a_wrong_command_is_an_error_with_a_reason)
{
    const Registry registry = echo();
    const auto reason = [&registry](const std::string& command) {
        const Result result = run(registry, command);
        EXPECT_EQ(result.outcome, Outcome::Error) << command;
        return result.reason;
    };
    EXPECT_EQ(reason("window open"), "unknown command 'window open'");
    EXPECT_EQ(reason("tray add a b kind=sni"),
              "tray add: 'b' is one word too many");
    EXPECT_EQ(reason("tray add kind=sni x=1"), "tray add: no argument 'x'");
    EXPECT_EQ(reason("tray add a kind=sni name=b"),
              "tray add: 'name' is given twice");
    EXPECT_EQ(reason("tray add a"), "tray add: 'kind' is missing");
    EXPECT_EQ(reason("tray; tray"), "not one command");
    EXPECT_EQ(reason("tray \""), "line 1: a quote is not closed");
}

TEST(RegistryTest, the_listing_shows_the_commands_and_their_parameters)
{
    EXPECT_EQ(echo().listing(),
              "tray\n    short\n"
              "tray add [<name>] kind=...\n    Add an icon\n"
              "      name: its name\n      kind: sni or xembed\n");
}

TEST(RegistryTest, a_reply_is_one_line_of_json)
{
    EXPECT_EQ(tiny::demo::reply_line("a", Result::ok()),
              R"({"command":"a","status":"ok","data":{}})");
    EXPECT_EQ(tiny::demo::reply_line(
                      "a", Result::fail("b", Json::object().set("c", 1))),
              R"({"command":"a","status":"fail","reason":"b","data":{"c":1}})");
    EXPECT_EQ(
            tiny::demo::reply_line("a", Result::unsupported("u")),
            R"({"command":"a","status":"unsupported","reason":"u","data":{}})");
    EXPECT_EQ(tiny::demo::reply_line("a", Result::manual("m")),
              R"({"command":"a","status":"manual","reason":"m","data":{}})");
    EXPECT_EQ(tiny::demo::event_line("tray.activated", Json::object()),
              R"({"event":"tray.activated","data":{}})");
}

TEST(ArgsTest, a_number_is_checked)
{
    const Args args({{"n", "12"}, {"bad", "1x"}, {"none", ""}, {"big", "99"}});
    EXPECT_EQ(args.integer("n", 0, 0, 20), 12);
    EXPECT_EQ(args.integer("missing", 5, 0, 20), 5);
    EXPECT_FALSE(args.integer("bad", 0, 0, 20));
    EXPECT_FALSE(args.integer("none", 0, 0, 20));
    EXPECT_FALSE(args.integer("big", 0, 0, 20));
    EXPECT_FALSE(args.integer("n", 0, 13, 20));
    EXPECT_FALSE(Args({{"n", "99999999999999999999"}}).integer("n", 0, 0, 9));
}

TEST(ArgsTest, a_flag_is_checked)
{
    const Args args({{"a", "1"}, {"b", "off"}, {"c", "maybe"}});
    EXPECT_EQ(args.flag("a", false), true);
    EXPECT_EQ(args.flag("b", true), false);
    EXPECT_EQ(args.flag("missing", true), true);
    EXPECT_FALSE(args.flag("c", true).has_value());
}
