#include <gtest/gtest.h>

#include "demo/command.h"

using tiny::demo::parse_script;
using tiny::demo::Statement;

namespace {

std::vector<Statement> parsed(const std::string& script)
{
    std::vector<Statement> out;
    std::string error;
    EXPECT_TRUE(parse_script(script, out, error)) << error;
    return out;
}

std::string refused(const std::string& script)
{
    std::vector<Statement> out;
    std::string error;
    EXPECT_FALSE(parse_script(script, out, error)) << script;
    return error;
}

using Words = std::vector<std::string>;
using Args = std::vector<std::pair<std::string, std::string>>;

} // namespace

TEST(CommandTest, words_and_arguments_are_split)
{
    const auto out = parsed("notify  send summary=Hi\ttimeout=0\r");
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].words, (Words{"notify", "send"}));
    EXPECT_EQ(out[0].args, (Args{{"summary", "Hi"}, {"timeout", "0"}}));
}

TEST(CommandTest, commands_end_at_a_line_break_or_a_semicolon)
{
    const auto out = parsed("a; b\n\n;\nc");
    ASSERT_EQ(out.size(), 3u);
    EXPECT_EQ(out[1].words, Words{"b"});
    EXPECT_EQ(out[2].line, 4);
}

TEST(CommandTest, a_comment_goes_to_the_end_of_the_line)
{
    const auto out = parsed("# first; not a command\na # b; c\nd x=#1");
    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(out[0].words, Words{"a"});
    EXPECT_EQ(out[1].args, (Args{{"x", "#1"}}));
}

TEST(CommandTest, quotes_keep_spaces_and_separators)
{
    const auto out = parsed(R"(n summary="a; \"b\" \\ \n \x" body='c\n d'e)");
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].args,
              (Args{{"summary", "a; \"b\" \\ \n \\x"}, {"body", "c\\n de"}}));
}

TEST(CommandTest, a_backslash_takes_the_next_character)
{
    const auto out = parsed(R"(a\ b c=\;d\)");
    EXPECT_EQ(out[0].words, Words{"a b"});
    EXPECT_EQ(out[0].args, (Args{{"c", ";d\\"}}));
}

TEST(CommandTest, a_quoted_equals_sign_makes_no_argument)
{
    const auto out = parsed(R"(expect "x=y" value=a=b empty=)");
    EXPECT_EQ(out[0].words, (Words{"expect", "x=y"}));
    EXPECT_EQ(out[0].args, (Args{{"value", "a=b"}, {"empty", ""}}));
}

TEST(CommandTest, a_backslash_at_the_end_of_a_line_continues_the_command)
{
    const auto out = parsed("a \\\nb x=1\\\r\n2 \\\n y=3\nc");
    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(out[0].words, (Words{"a", "b"}));
    EXPECT_EQ(out[0].args, (Args{{"x", "12"}, {"y", "3"}}));
    EXPECT_EQ(out[1].line, 5);
}

TEST(CommandTest, a_text_may_go_over_lines_and_the_lines_are_counted)
{
    const auto out = parsed("a b=\"1\n2\"\nc");
    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(out[1].line, 3);
}

TEST(CommandTest, a_wrong_script_is_refused_with_its_line)
{
    EXPECT_EQ(refused("a\nb \"c"), "line 2: a quote is not closed");
    EXPECT_EQ(refused("x=1"), "line 1: a command starts with its name");
    EXPECT_EQ(refused("a x=1 b"), "line 1: 'b' after the arguments");
    EXPECT_EQ(refused("a =1"), "line 1: '' is no name of an argument");
    EXPECT_EQ(refused("a X=1"), "line 1: 'X' is no name of an argument");
    EXPECT_EQ(refused("a x=1 x=2"), "line 1: 'x' is given twice");
}

TEST(CommandTest, nothing_gives_no_command)
{
    EXPECT_TRUE(parsed(" \n ; # c").empty());
}
