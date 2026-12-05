#include <gtest/gtest.h>

#include <vector>

#include "demo/core_commands.h"

using namespace tiny::demo;
using namespace std::chrono_literals;

namespace {

struct Sleep {
    Sleep() { add_core_commands(registry, timers); }

    void run(const std::string& command)
    {
        registry.run(command,
                     [this](const Result& r) { results.push_back(r); });
    }

    tiny::Timers timers;
    Registry registry;
    std::vector<Result> results;
};

} // namespace

TEST(CoreCommandsTest, sleep_is_done_after_its_time)
{
    Sleep s;
    const auto start = tiny::Timers::Clock::now();
    s.run("sleep 1.5");
    s.timers.run_due(start + 1s);
    EXPECT_TRUE(s.results.empty());
    s.timers.run_due(start + 10s);
    ASSERT_EQ(s.results.size(), 1u);
    EXPECT_EQ(s.results.front().outcome, Outcome::Ok);
}

TEST(CoreCommandsTest, sleep_refuses_what_is_no_time)
{
    for (const char* wrong : {"x", "1s", "-1", "nan", "3601", "''"}) {
        Sleep s;
        s.run(std::string("sleep ") + wrong);
        ASSERT_EQ(s.results.size(), 1u) << wrong;
        EXPECT_NE(s.results.front().reason.find("no number of seconds"),
                  std::string::npos);
        EXPECT_EQ(s.results.front().outcome, Outcome::Error) << wrong;
        EXPECT_TRUE(s.timers.empty());
    }
}
