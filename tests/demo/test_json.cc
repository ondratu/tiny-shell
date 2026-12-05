#include <gtest/gtest.h>

#include "demo/json.h"

using tiny::demo::Json;
using tiny::demo::json_string;

TEST(JsonTest, the_values_are_written_as_json)
{
    EXPECT_EQ(Json().dump(), "null");
    EXPECT_EQ(Json(true).dump(), "true");
    EXPECT_EQ(Json(false).dump(), "false");
    EXPECT_EQ(Json(-3).dump(), "-3");
    EXPECT_EQ(Json(7u).dump(), "7");
    EXPECT_EQ(Json("a").dump(), "\"a\"");
    EXPECT_EQ(Json(std::string("b")).dump(), "\"b\"");
    EXPECT_EQ(Json::array().dump(), "[]");
    EXPECT_EQ(Json::object().dump(), "{}");
}

TEST(JsonTest, an_object_keeps_the_order_and_a_key_once)
{
    Json value = Json::object();
    value.set("b", 1).set("a", Json::strings({"x", "y"})).set("b", 2);
    EXPECT_EQ(value.dump(), R"({"b":2,"a":["x","y"]})");
}

TEST(JsonTest, arrays_and_objects_nest)
{
    Json list = Json::array();
    list.push(Json::object().set("n", Json())).push(1);
    EXPECT_EQ(list.dump(), R"([{"n":null},1])");
}

TEST(JsonTest, what_a_string_may_not_hold_is_escaped)
{
    EXPECT_EQ(json_string("a\"b\\c"), R"("a\"b\\c")");
    EXPECT_EQ(json_string("1\n2\t3"), R"("1\n2\t3")");
    EXPECT_EQ(json_string(std::string("\x01\r", 2)), R"("\u0001\u000d")");
}

TEST(JsonTest, utf8_is_kept)
{
    const std::string text = "\xC5\x99 \xE2\x80\xA6 \xF0\x9F\x98\x80 "
                             "\xE0\xA0\x80 \xED\x9F\xBF \xF4\x8F\xBF\xBF";
    EXPECT_EQ(json_string(text), "\"" + text + "\"");
}

TEST(JsonTest, a_byte_that_is_no_utf8_becomes_the_replacement_character)
{
    const std::string bad = "\xEF\xBF\xBD";
    EXPECT_EQ(json_string("a\xFF"), "\"a" + bad + "\"");
    EXPECT_EQ(json_string("\x80"), "\"" + bad + "\"");
    // cut, overlong, a surrogate and above U+10FFFF
    EXPECT_EQ(json_string("\xC5"), "\"" + bad + "\"");
    EXPECT_EQ(json_string("\xC0\xAF"), "\"" + bad + bad + "\"");
    EXPECT_EQ(json_string("\xED\xA0\x80"), "\"" + bad + bad + bad + "\"");
    EXPECT_EQ(json_string("\xF4\x90\x80\x80"),
              "\"" + bad + bad + bad + bad + "\"");
    EXPECT_EQ(json_string("\xE2\x80x"), "\"" + bad + bad + "x\"");
}
