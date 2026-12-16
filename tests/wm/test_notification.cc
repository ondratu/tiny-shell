#include <gtest/gtest.h>

#include <chrono>
#include <string>

#include "wm/notification.h"

using std::chrono::milliseconds;
using tiny::wm::clean_text;
using tiny::wm::Notification;
using tiny::wm::notification_age_text;
using tiny::wm::notification_timeout;
using tiny::wm::of_application;
using tiny::wm::Urgency;

TEST(CleanText, plain_text_stays)
{
    EXPECT_EQ(clean_text("Hello, world", 100), "Hello, world");
    EXPECT_EQ(clean_text("", 100), "");
    EXPECT_EQ(clean_text("Příliš žluťoučký kůň", 100), "Příliš žluťoučký kůň");
}

TEST(CleanText, markup_is_dropped_only_when_the_text_has_it)
{
    EXPECT_EQ(clean_text("a <b>bold</b> <i>word</i>", 100, true),
              "a bold word");
    EXPECT_EQ(
            clean_text("<a href=\"http://x/?a=1&amp;b=2\">link</a>", 100, true),
            "link");
    EXPECT_EQ(clean_text("<img src=\"x.png\" alt=\"pic\"/>after", 100, true),
              "after");
    // a summary has no markup: what looks like it is text
    EXPECT_EQ(clean_text("a <b> c", 100), "a <b> c");
}

TEST(CleanText, entities_are_decoded)
{
    EXPECT_EQ(
            clean_text(
                    "1 &lt; 2 &amp;&amp; 3 &gt; 2 &quot;x&quot; &apos;y&apos;",
                    100, true),
            "1 < 2 && 3 > 2 \"x\" 'y'");
    EXPECT_EQ(clean_text("&#65;&#x42;", 100, true), "AB");
    // an entity that is not known, or is no character, stays as it is
    EXPECT_EQ(clean_text("&nbsp; &#0; &#xD800; &#99999999; &", 100, true),
              "&nbsp; &#0; &#xD800; &#99999999; &");
    // decoded once: this is the text "&lt;" and not "<"
    EXPECT_EQ(clean_text("&amp;lt;", 100, true), "&lt;");
}

TEST(CleanText, a_broken_tag_does_not_eat_the_text_for_ever)
{
    EXPECT_EQ(clean_text("start <b unfinished", 100, true), "start ");
    EXPECT_EQ(clean_text("a < b", 100, true), "a < b");
    EXPECT_EQ(clean_text("<<b>>x", 100, true), "<>x");
}

TEST(CleanText, control_characters_are_removed)
{
    EXPECT_EQ(clean_text(std::string("a\x01"
                                     "b\x1b[31mc\x7f"
                                     "d",
                                     11),
                         100),
              "ab[31mcd");
    EXPECT_EQ(clean_text(std::string("a\0b", 3), 100), "ab");
    EXPECT_EQ(clean_text("line\none\ttab\r", 100), "line\none tab");
    EXPECT_EQ(clean_text("line\none", 100, false, true), "line one");
}

TEST(CleanText, characters_that_turn_the_text_around_are_removed)
{
    // made of bytes, so no tool takes the source for an attack
    const std::string override{'\xE2', '\x80', '\xAE'}; // U+202E
    const std::string isolate{'\xE2', '\x81', '\xA6'};  // U+2066
    const std::string pop{'\xE2', '\x81', '\xA9'};      // U+2069
    EXPECT_EQ(clean_text("invoice" + override + "fdp.exe", 100),
              "invoicefdp.exe");
    EXPECT_EQ(clean_text("a" + isolate + "b" + pop, 100), "ab");
    // the letters of a language that is written from the right stay
    EXPECT_EQ(clean_text("\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D", 100),
              "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D");
}

TEST(CleanText, bytes_that_are_no_utf8_are_removed)
{
    EXPECT_EQ(clean_text("a\xff"
                         "b",
                         100),
              "ab");
    EXPECT_EQ(clean_text("a\xc3", 100), "a"); // cut in the middle
    EXPECT_EQ(clean_text("a\xc0\xaf"
                         "b",
                         100),
              "ab"); // overlong
    EXPECT_EQ(clean_text("a\xed\xa0\x80"
                         "b",
                         100),
              "ab"); // a surrogate
    EXPECT_EQ(clean_text("a\xf4\x90\x80\x80"
                         "b",
                         100),
              "ab"); // over U+10FFFF
    EXPECT_EQ(clean_text("\xf0\x9f\x98\x80", 100), "\xf0\x9f\x98\x80");
}

TEST(CleanText, the_limit_cuts_between_characters)
{
    EXPECT_EQ(clean_text("abcdef", 3), "abc");
    EXPECT_EQ(clean_text("abc", 3), "abc");
    EXPECT_EQ(clean_text("aěb", 2), "a"); // ě has two bytes
    EXPECT_EQ(clean_text("aěb", 3), "aě");
    EXPECT_EQ(clean_text("abc", 0), "");
    // the limit is of the text that is left, not of the markup
    EXPECT_EQ(clean_text("<b>ab</b>", 2, true), "ab");
}

TEST(CleanText, a_huge_text_is_handled)
{
    const std::string big(5 * 1024 * 1024, '<');
    EXPECT_LE(clean_text(big, 100, true).size(), 100u);
    const std::string tags = std::string(100000, '<') + "x";
    EXPECT_LE(clean_text(tags, 100, true).size(), 100u);
}

TEST(NotificationTimeout, zero_means_never_and_minus_one_the_default)
{
    EXPECT_EQ(notification_timeout(0, Urgency::Normal), milliseconds(0));
    EXPECT_EQ(notification_timeout(-1, Urgency::Normal), milliseconds(5000));
    EXPECT_EQ(notification_timeout(-1, Urgency::Low), milliseconds(5000));
    EXPECT_EQ(notification_timeout(3000, Urgency::Normal), milliseconds(3000));
}

TEST(NotificationTimeout, a_critical_one_stays_until_it_is_closed)
{
    EXPECT_EQ(notification_timeout(-1, Urgency::Critical), milliseconds(0));
    EXPECT_EQ(notification_timeout(3000, Urgency::Critical), milliseconds(0));
}

TEST(NotificationTimeout, nonsense_is_limited)
{
    EXPECT_EQ(notification_timeout(-5, Urgency::Normal), milliseconds(5000));
    EXPECT_EQ(notification_timeout(INT64_MIN, Urgency::Normal),
              milliseconds(5000));
    EXPECT_EQ(notification_timeout(INT64_MAX, Urgency::Normal),
              std::chrono::minutes(10));
    EXPECT_EQ(notification_timeout(1, Urgency::Normal), milliseconds(1000));
    EXPECT_EQ(notification_timeout(500, Urgency::Normal), milliseconds(1000));
}

TEST(OfApplication, the_name_is_the_id_of_the_desktop_file_without_a_suffix)
{
    EXPECT_TRUE(of_application("firefox", "firefox.desktop", "", ""));
    EXPECT_TRUE(of_application("firefox.desktop", "firefox.desktop", "", ""));
    EXPECT_FALSE(of_application("fire", "firefox.desktop", "", ""));
    EXPECT_FALSE(of_application("firefox", "chromium.desktop", "", ""));
}

TEST(OfApplication, the_class_of_the_window_is_the_other_way)
{
    EXPECT_TRUE(of_application("Firefox", "", "firefox", "Navigator"));
    EXPECT_TRUE(of_application("navigator", "", "firefox", "Navigator"));
    EXPECT_TRUE(of_application("firefox", "", "Firefox", "Navigator"));
    EXPECT_FALSE(of_application("web", "", "firefox", "Navigator"));
}

TEST(OfApplication, nothing_is_no_application)
{
    EXPECT_FALSE(of_application("", "", "", ""));
    EXPECT_FALSE(of_application("", "a.desktop", "a", "a"));
    EXPECT_FALSE(of_application(".desktop", "mail.desktop", "", ""));
}

TEST(NotificationApplication, the_entry_and_then_the_name_of_the_program)
{
    Notification note;
    EXPECT_TRUE(note.application_names().empty());
    note.app_name = "Firefox";
    EXPECT_EQ(note.application_names(), (std::vector<std::string>{"Firefox"}));
    note.desktop_entry = "org.mozilla.firefox";
    EXPECT_EQ(note.application_names(),
              (std::vector<std::string>{"org.mozilla.firefox", "Firefox"}));
}

TEST(NotificationApplication, a_window_is_of_any_of_the_names)
{
    Notification note;
    note.app_name = "Firefox";
    note.desktop_entry = "org.mozilla.firefox";
    EXPECT_TRUE(note.is_of_application("org.mozilla.firefox.desktop", "", ""));
    EXPECT_TRUE(note.is_of_application("", "firefox", "Navigator"));
    EXPECT_FALSE(note.is_of_application("chromium.desktop", "chromium", "x"));
    EXPECT_FALSE(Notification().is_of_application("a.desktop", "a", "a"));
}

TEST(NotificationAge, a_new_one_is_now_and_an_unknown_one_says_nothing)
{
    using namespace std::chrono;
    const system_clock::time_point now{hours(1000000)};
    EXPECT_EQ(notification_age_text(now, now), "now");
    EXPECT_EQ(notification_age_text(now - seconds(59), now), "now");
    EXPECT_EQ(notification_age_text(now + minutes(5), now), "now");
    EXPECT_EQ(notification_age_text(system_clock::time_point{}, now), "");
}

TEST(NotificationAge, minutes_hours_and_days_are_rounded_down)
{
    using namespace std::chrono;
    const system_clock::time_point now{hours(1000000)};
    EXPECT_EQ(notification_age_text(now - minutes(1), now), "1 min ago");
    EXPECT_EQ(notification_age_text(now - minutes(59), now), "59 min ago");
    EXPECT_EQ(notification_age_text(now - minutes(60), now), "1 h ago");
    EXPECT_EQ(notification_age_text(now - hours(23) - minutes(59), now),
              "23 h ago");
    EXPECT_EQ(notification_age_text(now - hours(24), now), "1 d ago");
    EXPECT_EQ(notification_age_text(now - hours(24 * 40), now), "40 d ago");
}
