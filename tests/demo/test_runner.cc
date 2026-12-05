#include <gtest/gtest.h>

#include <memory>

#include "demo/runner.h"

using tiny::demo::Args;
using tiny::demo::Done;
using tiny::demo::Registry;
using tiny::demo::Result;
using tiny::demo::Runner;

namespace {

class RunnerTest : public ::testing::Test {
  protected:
    RunnerTest()
    {
        add("pass", Result::ok());
        add("check", Result::fail("no"));
        add("missing", Result::unsupported("none"));
        add("look", Result::manual("see"));
        add("broken", Result::error("bad value"));
        registry.add({"later", "", {}, [this](const Args&, const Done& done) {
                          waiting.push_back(done);
                      }});
    }

    void add(const std::string& name, const Result& result)
    {
        registry.add({name, "", {}, [result](const Args&, const Done& done) {
                          done(result);
                      }});
    }

    std::unique_ptr<Runner> runner(bool strict = false)
    {
        return std::make_unique<Runner>(
                registry,
                [this](const std::string& line) { lines.push_back(line); },
                strict);
    }

    //! The exit status of a script whose commands answer at once
    int run(const std::string& script, bool strict = false)
    {
        lines.clear();
        auto one = runner(strict);
        if (one->load(script)) {
            one->start([this] { ++finished; });
            EXPECT_TRUE(one->done());
        }
        return one->exit_status();
    }

    Registry registry;
    std::vector<Done> waiting;
    std::vector<std::string> lines;
    int finished = 0;
};

} // namespace

TEST_F(RunnerTest, the_exit_status_says_how_it_went)
{
    EXPECT_EQ(run("pass; look; missing"), 0);
    EXPECT_EQ(lines.size(), 3u);
    EXPECT_EQ(finished, 1);
    EXPECT_EQ(run("pass; check; pass"), 1);
    EXPECT_EQ(lines.size(), 3u); // a failed check does not end the script
    EXPECT_EQ(run("missing", true), 1);
    EXPECT_EQ(run(""), 0);
}

TEST_F(RunnerTest, a_wrong_command_in_the_script_runs_nothing)
{
    EXPECT_EQ(run("pass\nnonsense"), 2);
    ASSERT_EQ(lines.size(), 1u);
    EXPECT_EQ(lines[0], R"({"command":"","status":"error","reason":)"
                        R"("line 2: unknown command 'nonsense'","data":{}})");
    EXPECT_EQ(run("\""), 2);
}

TEST_F(RunnerTest, an_error_while_it_runs_ends_the_script)
{
    EXPECT_EQ(run("broken; pass"), 2);
    EXPECT_EQ(lines.size(), 1u);
}

TEST_F(RunnerTest, the_next_command_waits_for_the_result)
{
    auto one = runner();
    ASSERT_TRUE(one->load("later; later; pass"));
    one->start([this] { ++finished; });
    ASSERT_EQ(waiting.size(), 1u);
    EXPECT_TRUE(lines.empty());
    EXPECT_EQ(one->exit_status(), 1); // not at its end
    waiting[0](Result::ok());
    ASSERT_EQ(waiting.size(), 2u);
    waiting[0](Result::fail("a second result is ignored"));
    EXPECT_EQ(lines.size(), 1u);
    waiting[1](Result::ok());
    EXPECT_TRUE(one->done());
    EXPECT_EQ(finished, 1);
    EXPECT_EQ(one->exit_status(), 0);
    waiting[1](Result::fail("after the end"));
    EXPECT_EQ(one->exit_status(), 0);
}

TEST_F(RunnerTest, a_result_after_the_runner_is_gone_does_nothing)
{
    auto one = runner();
    ASSERT_TRUE(one->load("later"));
    one->start({});
    one.reset();
    waiting.at(0)(Result::ok());
    EXPECT_TRUE(lines.empty());
}

TEST_F(RunnerTest, a_wrong_value_in_the_script_runs_nothing)
{
    registry.add({"even",
                  "",
                  {{"n", "", true, true}},
                  [](const Args&, const Done& done) { done(Result::ok()); },
                  [](const Args& args) {
                      return args.get("n") == "2" ? "" : "not even";
                  }});
    EXPECT_EQ(run("pass; even 2"), 0);
    EXPECT_EQ(run("pass; even 3"), 2);
    ASSERT_EQ(lines.size(), 1u);
    EXPECT_NE(lines[0].find("line 1: even: not even"), std::string::npos);
}

TEST_F(RunnerTest, an_aborted_script_says_which_command_did_not_end)
{
    auto one = runner();
    ASSERT_TRUE(one->load("later; pass"));
    one->start([this] { ++finished; });
    one->abort("closed");
    EXPECT_TRUE(one->done());
    EXPECT_EQ(finished, 1);
    EXPECT_EQ(one->exit_status(), 1);
    ASSERT_EQ(lines.size(), 1u);
    EXPECT_EQ(lines[0], R"({"command":"later","status":"fail",)"
                        R"("reason":"closed","data":{}})");
    one->abort("again");
    waiting.at(0)(Result::ok());
    EXPECT_EQ(lines.size(), 1u);
}

TEST_F(RunnerTest, a_long_script_does_not_use_up_the_stack)
{
    std::string script;
    for (int i = 0; i < 100000; ++i) {
        script += "pass;";
    }
    EXPECT_EQ(run(script), 0);
    EXPECT_EQ(lines.size(), 100000u);
}
