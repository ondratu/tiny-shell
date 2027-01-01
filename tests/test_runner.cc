#include <gtest/gtest.h>

#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "runner.h"

using namespace std::chrono_literals;
using tiny::FdWatch;
using tiny::Runner;
using tiny::RunResult;
using tiny::Timers;

namespace {

//! The loop of the shell, without X: runs until `done` or a second passes
class Loop {
  public:
    Timers timers;
    FdWatch watches;

    template <class Done>
    bool run_until(Done done)
    {
        const auto end = Timers::Clock::now() + 5s;
        while (!done() && Timers::Clock::now() < end) {
            std::vector<pollfd> fds;
            std::vector<FdWatch::Id> ids;
            watches.prepare(fds, ids);
            const int wait = std::min(timers.timeout_ms(), 50);
            poll(fds.data(), tiny::poll_count(fds), wait < 0 ? 50 : wait);
            timers.run_due();
            watches.dispatch(fds, ids, 0);
        }
        return done();
    }
};

} // namespace

TEST(RunnerTest, collects_the_output_and_the_status)
{
    Loop loop;
    Runner runner(loop.timers, loop.watches);
    std::optional<RunResult> got;
    ASSERT_TRUE(runner.run({"sh", "-c", "printf 'a b'; exit 0"},
                           [&](const RunResult& r) { got = r; }));
    EXPECT_EQ(runner.running(), 1u);
    ASSERT_TRUE(loop.run_until([&] { return got.has_value(); }));
    const RunResult result = got.value_or(RunResult{});
    EXPECT_TRUE(result.ok);
    EXPECT_EQ(result.status, 0);
    EXPECT_EQ(result.output, "a b");
    EXPECT_FALSE(result.timed_out);
    EXPECT_EQ(runner.running(), 0u);
    EXPECT_TRUE(loop.watches.empty());
    EXPECT_TRUE(loop.timers.empty());
}

TEST(RunnerTest, a_failure_is_not_ok)
{
    Loop loop;
    Runner runner(loop.timers, loop.watches);
    std::optional<RunResult> got;
    ASSERT_TRUE(runner.run({"sh", "-c", "echo oops; exit 3"},
                           [&](const RunResult& r) { got = r; }));
    ASSERT_TRUE(loop.run_until([&] { return got.has_value(); }));
    const RunResult result = got.value_or(RunResult{});
    EXPECT_FALSE(result.ok);
    EXPECT_EQ(result.status, 3);
    EXPECT_EQ(result.output, "oops\n");
}

TEST(RunnerTest, a_signal_is_a_status_of_minus_one)
{
    Loop loop;
    Runner runner(loop.timers, loop.watches);
    std::optional<RunResult> got;
    ASSERT_TRUE(runner.run({"sh", "-c", "kill -9 $$"},
                           [&](const RunResult& r) { got = r; }));
    ASSERT_TRUE(loop.run_until([&] { return got.has_value(); }));
    const RunResult result = got.value_or(RunResult{});
    EXPECT_FALSE(result.ok);
    EXPECT_EQ(result.status, -1);
}

TEST(RunnerTest, a_program_that_does_not_exist_is_not_started)
{
    Loop loop;
    Runner runner(loop.timers, loop.watches);
    bool called = false;
    errno = 0;
    EXPECT_FALSE(runner.run({"/nonexistent/tiny-program"},
                            [&](const RunResult&) { called = true; }));
    EXPECT_EQ(errno, ENOENT);
    EXPECT_FALSE(runner.run({}, [&](const RunResult&) { called = true; }));
    EXPECT_EQ(runner.running(), 0u);
    EXPECT_FALSE(called);
}

TEST(RunnerTest, a_program_that_is_too_slow_is_killed)
{
    Loop loop;
    Runner runner(loop.timers, loop.watches);
    std::optional<RunResult> got;
    Runner::Options options;
    options.timeout = 100ms;
    ASSERT_TRUE(runner.run(
            {"sh", "-c", "echo start; sleep 30"},
            [&](const RunResult& r) { got = r; }, options));
    ASSERT_TRUE(loop.run_until([&] { return got.has_value(); }));
    const RunResult result = got.value_or(RunResult{});
    EXPECT_TRUE(result.timed_out);
    EXPECT_FALSE(result.ok);
    EXPECT_EQ(result.output, "start\n");
    EXPECT_TRUE(loop.watches.empty());
}

TEST(RunnerTest, the_output_is_cut_at_the_limit)
{
    Loop loop;
    Runner runner(loop.timers, loop.watches);
    std::optional<RunResult> got;
    Runner::Options options;
    options.max_output = 10;
    ASSERT_TRUE(runner.run(
            {"sh", "-c", "printf '0123456789abcdef'"},
            [&](const RunResult& r) { got = r; }, options));
    ASSERT_TRUE(loop.run_until([&] { return got.has_value(); }));
    const RunResult result = got.value_or(RunResult{});
    EXPECT_EQ(result.output, "0123456789");
    EXPECT_TRUE(result.truncated);
    EXPECT_TRUE(result.ok); // it ended well, only the output is not all here
}

TEST(RunnerTest, a_function_may_start_another_program)
{
    Loop loop;
    Runner runner(loop.timers, loop.watches);
    std::string seen;
    ASSERT_TRUE(runner.run({"echo", "one"}, [&](const RunResult& first) {
        seen = first.output;
        EXPECT_TRUE(runner.run({"echo", "two"}, [&](const RunResult& second) {
            seen += second.output;
        }));
    }));
    ASSERT_TRUE(loop.run_until([&] { return seen == "one\ntwo\n"; }));
}

TEST(RunnerTest, cancel_kills_the_programs_and_calls_nothing)
{
    Loop loop;
    bool called = false;
    {
        Runner runner(loop.timers, loop.watches);
        ASSERT_TRUE(runner.run({"sleep", "30"},
                               [&](const RunResult&) { called = true; }));
        runner.cancel_all();
        EXPECT_EQ(runner.running(), 0u);
        ASSERT_TRUE(runner.run({"sleep", "30"},
                               [&](const RunResult&) { called = true; }));
    } // the destructor kills the second one
    EXPECT_FALSE(called);
    EXPECT_TRUE(loop.watches.empty());
    EXPECT_TRUE(loop.timers.empty());
}

TEST(RunnerTest, a_program_that_floods_its_output_does_not_hold_the_loop)
{
    Loop loop;
    Runner runner(loop.timers, loop.watches);
    std::optional<RunResult> got;
    Runner::Options options;
    options.timeout = 100ms;
    options.max_output = 1000;
    const auto start = Timers::Clock::now();
    ASSERT_TRUE(
            runner.run({"yes"}, [&](const RunResult& r) { got = r; }, options));
    ASSERT_TRUE(loop.run_until([&] { return got.has_value(); }));
    const RunResult result = got.value_or(RunResult{});
    EXPECT_TRUE(result.timed_out);
    EXPECT_TRUE(result.truncated);
    // the time limit runs between the reads, it is not kept waiting
    EXPECT_LT(Timers::Clock::now() - start, 800ms);
}

TEST(RunnerTest, a_program_that_closed_its_output_leaves_no_timer_behind)
{
    Loop loop;
    bool called = false;
    {
        Runner runner(loop.timers, loop.watches);
        // the end of the output is seen while the program still runs: the
        // status is asked for again later, by a timer
        ASSERT_TRUE(runner.run({"sh", "-c", "exec >&-; sleep 30"},
                               [&](const RunResult&) { called = true; }));
        ASSERT_TRUE(loop.run_until([&] { return loop.watches.empty(); }));
        ASSERT_FALSE(loop.timers.empty());
    } // the destructor must take the timers with it
    EXPECT_TRUE(loop.timers.empty());
    // nothing of the runner that is gone is called (see also the sanitizers)
    loop.timers.run_due(Timers::Clock::now() + 1h);
    EXPECT_FALSE(called);
}

TEST(RunnerTest, a_watched_program_gives_its_lines_as_they_come)
{
    Loop loop;
    Runner runner(loop.timers, loop.watches);
    std::vector<std::string> lines;
    bool ended = false;
    // the second line is written in two pieces, the last one has no end
    ASSERT_NE(runner.watch(
                      {"sh", "-c",
                       "printf 'one\\n\\ntw'; sleep 0.1; "
                       "printf 'o\\nrest'"},
                      [&](const std::string& l) { lines.push_back(l); },
                      [&](const RunResult&) { ended = true; }),
              0u);
    EXPECT_TRUE(loop.timers.empty()) << "no time limit";
    ASSERT_TRUE(loop.run_until([&] { return ended; }));
    EXPECT_EQ(lines, (std::vector<std::string>{"one", "", "two"}));
    EXPECT_EQ(runner.running(), 0u);
    EXPECT_TRUE(loop.watches.empty());
}

TEST(RunnerTest, a_line_that_is_too_long_is_dropped)
{
    Loop loop;
    Runner runner(loop.timers, loop.watches);
    std::vector<std::string> lines;
    bool ended = false;
    ASSERT_NE(runner.watch(
                      {"sh", "-c",
                       "printf '%5000s\\n' x; printf '%4096s\\n' y; "
                       "echo short"},
                      [&](const std::string& l) { lines.push_back(l); },
                      [&](const RunResult&) { ended = true; }),
              0u);
    ASSERT_TRUE(loop.run_until([&] { return ended; }));
    ASSERT_EQ(lines.size(), 2u);
    EXPECT_EQ(lines[0].size(), Runner::max_line);
    EXPECT_EQ(lines[1], "short");
}

TEST(RunnerTest, a_watched_program_that_closed_its_output_is_killed)
{
    Loop loop;
    Runner runner(loop.timers, loop.watches);
    std::optional<RunResult> got;
    ASSERT_NE(runner.watch(
                      {"sh", "-c", "exec >&-; sleep 30"},
                      [](const std::string&) {},
                      [&](const RunResult& r) { got = r; }),
              0u);
    ASSERT_TRUE(loop.run_until([&] { return got.has_value(); }));
    EXPECT_FALSE(got.value_or(RunResult{}).ok);
    EXPECT_TRUE(loop.timers.empty());
}

TEST(RunnerTest, stop_ends_a_watched_program_without_a_call)
{
    Loop loop;
    Runner runner(loop.timers, loop.watches);
    int lines = 0;
    bool ended = false;
    unsigned long id = 0;
    // stopped by its own function: the lines already read are not given
    id = runner.watch(
            {"sh", "-c", "printf 'a\\nb\\n'; sleep 30"},
            [&](const std::string&) {
                ++lines;
                runner.stop(id);
                runner.stop(id); // twice is harmless
            },
            [&](const RunResult&) { ended = true; });
    ASSERT_NE(id, 0u);
    ASSERT_TRUE(loop.run_until([&] { return runner.running() == 0; }));
    EXPECT_EQ(lines, 1);
    EXPECT_FALSE(ended);
    EXPECT_TRUE(loop.watches.empty());
}

TEST(RunnerTest, a_line_function_may_destroy_the_runner)
{
    Loop loop;
    auto runner = std::make_unique<Runner>(loop.timers, loop.watches);
    int lines = 0;
    ASSERT_NE(runner->watch(
                      {"sh", "-c", "printf 'a\\nb\\n'; sleep 30"},
                      [&](const std::string&) {
                          ++lines;
                          runner.reset();
                      },
                      [](const RunResult&) {}),
              0u);
    ASSERT_TRUE(loop.run_until([&] { return runner == nullptr; }));
    EXPECT_EQ(lines, 1);
    EXPECT_TRUE(loop.watches.empty());
}

TEST(RunnerTest, a_program_that_is_not_there_is_not_watched)
{
    Loop loop;
    Runner runner(loop.timers, loop.watches);
    EXPECT_EQ(runner.watch(
                      {"/nonexistent/tiny-program"}, [](const std::string&) {},
                      [](const RunResult&) {}),
              0u);
    EXPECT_EQ(errno, ENOENT);
    EXPECT_EQ(runner.running(), 0u);
}

TEST(RunnerTest, a_program_that_is_read_does_not_ignore_sigpipe)
{
    Loop loop;
    Runner runner(loop.timers, loop.watches);
    std::optional<RunResult> got;
    struct sigaction ignore = {};
    struct sigaction saved = {};
    ignore.sa_handler = SIG_IGN;
    sigaction(SIGPIPE, &ignore, &saved);
    // a shell can't reset a signal that it got ignored
    const bool started =
            runner.run({"sh", "-c", "kill -PIPE $$; echo survived"},
                       [&](const RunResult& r) { got = r; });
    sigaction(SIGPIPE, &saved, nullptr);
    ASSERT_TRUE(started);
    ASSERT_TRUE(loop.run_until([&] { return got.has_value(); }));
    EXPECT_EQ(got.value_or(RunResult{}).output, "");
}

#ifdef __linux__
TEST(RunnerTest, a_watched_program_dies_with_a_shell_that_did_not_stop_it)
{
    int fds[2];
    ASSERT_EQ(pipe(fds), 0);
    const pid_t shell = fork();
    if (shell == 0) {
        close(fds[0]);
        Loop loop;
        Runner runner(loop.timers, loop.watches);
        // tells its pid and then says nothing more, so no SIGPIPE ends it
        runner.watch(
                {"sh", "-c", "echo $$; exec sleep 30"},
                [&](const std::string& line) {
                    const ssize_t n = write(fds[1], line.data(), line.size());
                    _exit(n > 0 ? 0 : 1); // no destructor runs
                },
                [](const RunResult&) {});
        loop.run_until([] { return false; });
        _exit(1);
    }
    close(fds[1]);
    char text[32] = {};
    const ssize_t got = read(fds[0], text, sizeof(text) - 1);
    close(fds[0]);
    waitpid(shell, nullptr, 0);
    ASSERT_GT(got, 0);
    const pid_t monitor = static_cast<pid_t>(std::strtol(text, nullptr, 10));
    ASSERT_GT(monitor, 0);
    // gone, or a zombie that nobody has collected yet
    const auto ended = [monitor] {
        std::ifstream stat("/proc/" + std::to_string(monitor) + "/stat");
        std::string line;
        return !std::getline(stat, line) ||
               line.find(") Z ") != std::string::npos;
    };
    Loop loop;
    EXPECT_TRUE(loop.run_until(ended));
}
#endif
