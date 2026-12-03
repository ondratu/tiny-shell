#include <gtest/gtest.h>

#include <csignal>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>

#include "spawn.h"

namespace {

template <class Done>
bool wait_for(Done done)
{
    for (int i = 0; i < 300; ++i) {
        if (done()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

std::filesystem::path temp_file(const char* name)
{
    auto path = std::filesystem::temp_directory_path() /
                (std::string(name) + std::to_string(getpid()));
    std::filesystem::remove(path);
    return path;
}

} // namespace

TEST(SpawnTest, runs_the_command)
{
    const auto marker = temp_file("tiny-spawn-run-");
    EXPECT_GT(tiny::spawn_shell("touch " + marker.string()), 0);
    EXPECT_TRUE(wait_for([&] { return std::filesystem::exists(marker); }));
    std::filesystem::remove(marker);
}

TEST(SpawnTest, the_environment_of_the_program_is_changed)
{
    const auto out = temp_file("tiny-spawn-env-");
    setenv("TINY_SPAWN_REMOVED", "old", 1);
    setenv("TINY_SPAWN_KEPT", "kept", 1);

    ASSERT_GT(tiny::spawn({"/bin/sh", "-c",
                           "echo \"$TINY_SPAWN_SET|$TINY_SPAWN_REMOVED|"
                           "$TINY_SPAWN_KEPT\" > " +
                                   out.string()},
                          "", {"TINY_SPAWN_SET=a=b", "TINY_SPAWN_REMOVED"}),
              0);
    ASSERT_TRUE(wait_for([&] {
        return std::filesystem::exists(out) &&
               std::filesystem::file_size(out) > 0;
    }));
    std::ifstream in(out);
    std::string line;
    std::getline(in, line);
    EXPECT_EQ(line, "a=b||kept"); // a value may have an equal sign
    unsetenv("TINY_SPAWN_REMOVED");
    unsetenv("TINY_SPAWN_KEPT");
    std::filesystem::remove(out);
}

TEST(SpawnTest, child_leads_its_own_session)
{
    const auto out = temp_file("tiny-spawn-sid-");
    // ps differs between systems (busybox has no sid); a process group
    // with the id of the shell exists only if the shell leads its session
    const pid_t pid =
            tiny::spawn_shell("kill -0 -$$ && echo ok > " + out.string());
    ASSERT_GT(pid, 0);
    ASSERT_TRUE(wait_for([&] { return std::filesystem::exists(out); }));
    EXPECT_NE(getsid(0), pid);
    std::filesystem::remove(out);
}

TEST(SpawnTest, finished_children_are_reaped)
{
    tiny::reap_children();
    const pid_t pid = tiny::spawn({"true"});
    ASSERT_GT(pid, 0);
    // a reaped child is gone: waitpid has nothing to wait for
    EXPECT_TRUE(wait_for([&] { return waitpid(pid, nullptr, WNOHANG) < 0; }));
}

TEST(SpawnTest, shell_command_line_has_shell_features)
{
    const auto marker = temp_file("tiny-spawn-shell-");
    EXPECT_GT(tiny::spawn_shell("echo a | cat > " + marker.string()), 0);
    EXPECT_TRUE(wait_for([&] {
        return std::filesystem::exists(marker) &&
               std::filesystem::file_size(marker) > 0;
    }));
    std::filesystem::remove(marker);
}

TEST(SpawnTest, shell_runs_a_whole_command_line)
{
    const auto marker = temp_file("tiny-spawn-and-");
    EXPECT_GT(tiny::spawn_shell("true && touch " + marker.string()), 0);
    EXPECT_TRUE(wait_for([&] { return std::filesystem::exists(marker); }));
    std::filesystem::remove(marker);
}

TEST(SpawnTest, arguments_are_passed_without_a_shell)
{
    const auto marker = temp_file("tiny-spawn a b;c-");
    EXPECT_GT(tiny::spawn({"touch", marker.string()}), 0);
    EXPECT_TRUE(wait_for([&] { return std::filesystem::exists(marker); }));
    std::filesystem::remove(marker);
}

TEST(SpawnTest, unknown_program_is_reported)
{
    tiny::reap_children();
    errno = 0;
    EXPECT_EQ(tiny::spawn({"/nonexistent/program"}), -1);
    EXPECT_EQ(errno, ENOENT);
}

TEST(SpawnTest, empty_command_is_refused)
{
    errno = 0;
    EXPECT_EQ(tiny::spawn({}), -1);
    EXPECT_EQ(errno, EINVAL);
    EXPECT_EQ(tiny::spawn({""}), -1);
}

TEST(SpawnTest, unknown_shell_command_does_not_stop_the_caller)
{
    tiny::reap_children();
    EXPECT_GT(tiny::spawn_shell("/nonexistent/program"), 0);
}

namespace {

// Lowers a limit of the process to zero for the lifetime of the object.
class NoResource {
  public:
    explicit NoResource(int resource_arg): resource(resource_arg)
    {
        getrlimit(resource, &old);
        rlimit none = old;
        none.rlim_cur = 0;
        setrlimit(resource, &none);
    }

    ~NoResource() { setrlimit(resource, &old); }

  private:
    int resource;
    rlimit old = {};
};

} // namespace

TEST(SpawnTest, no_free_descriptor_is_reported)
{
    errno = 0;
    pid_t pid = 0;
    {
        const NoResource limit(RLIMIT_NOFILE);
        pid = tiny::spawn({"true"});
    }

    EXPECT_EQ(pid, -1);
    EXPECT_EQ(errno, EMFILE);
}

TEST(SpawnTest, failed_fork_is_reported)
{
    if (geteuid() == 0) {
        GTEST_SKIP() << "the limit of processes does not apply to root";
    }
    errno = 0;
    pid_t pid = 0;
    {
        const NoResource limit(RLIMIT_NPROC);
        pid = tiny::spawn({"true"});
    }

    EXPECT_EQ(pid, -1);
    EXPECT_EQ(errno, EAGAIN);
}

TEST(SpawnCommandTest, plain_words_are_started_without_a_shell)
{
    const auto marker = temp_file("tiny-spawn-cmd-");
    EXPECT_GT(tiny::spawn_command("  touch   " + marker.string() + " "), 0);
    EXPECT_TRUE(wait_for([&] { return std::filesystem::exists(marker); }));
    std::filesystem::remove(marker);
}

TEST(SpawnCommandTest, missing_program_is_reported)
{
    EXPECT_EQ(tiny::spawn_command("tiny-no-such-program --flag"), -1);
    EXPECT_EQ(errno, ENOENT);
    EXPECT_EQ(tiny::spawn_command("   "), -1);
}

TEST(SpawnCommandTest, shell_syntax_goes_to_the_shell)
{
    const auto marker = temp_file("tiny-spawn-cmd-sh-");
    EXPECT_GT(tiny::spawn_command("echo a | cat > " + marker.string()), 0);
    EXPECT_TRUE(wait_for([&] {
        return std::filesystem::exists(marker) &&
               std::filesystem::file_size(marker) > 0;
    }));
    std::filesystem::remove(marker);

    EXPECT_GT(tiny::spawn_command("FOO=1 true"), 0);
    EXPECT_GT(tiny::spawn_command("true \"quoted arg\""), 0);
}

TEST(SpawnTest, child_does_not_inherit_blocked_signals)
{
    {
        // only Linux procfs tells the mask (NetBSD has another format)
        std::ifstream status("/proc/self/status");
        std::string line;
        while (std::getline(status, line) && line.rfind("SigBlk:", 0) != 0) {}
        if (line.rfind("SigBlk:", 0) != 0) {
            GTEST_SKIP() << "no SigBlk in /proc/self/status";
        }
    }

    const auto out = temp_file("tiny-spawn-mask-");
    sigset_t block;
    sigset_t before;
    sigemptyset(&block);
    sigaddset(&block, SIGUSR1);
    sigprocmask(SIG_BLOCK, &block, &before);

    // the status of cp itself (a shell would clear the mask on its own)
    const pid_t pid = tiny::spawn({"cp", "/proc/self/status", out.string()});
    sigprocmask(SIG_SETMASK, &before, nullptr);

    ASSERT_GT(pid, 0);
    ASSERT_TRUE(wait_for([&] {
        return std::filesystem::exists(out) &&
               std::filesystem::file_size(out) > 0;
    }));
    std::ifstream in(out);
    std::string line;
    while (std::getline(in, line) && line.rfind("SigBlk:", 0) != 0) {}
    ASSERT_EQ(line.rfind("SigBlk:", 0), 0u) << "no SigBlk line";
    EXPECT_EQ(line.find_first_not_of("SigBlk: \t0"), std::string::npos) << line;
    std::filesystem::remove(out);
}

TEST(SpawnCommandTest, any_blank_separates_the_words)
{
    EXPECT_GT(tiny::spawn_command("true\r"), 0);
    EXPECT_GT(tiny::spawn_command("\vtrue\f"), 0);
}

TEST(SiblingProgramTest, a_program_next_to_the_running_one)
{
    const auto dir = std::filesystem::temp_directory_path() /
                     ("tiny-sibling" + std::to_string(getpid()));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::ofstream(dir / "main") << "#!/bin/sh\n";
    std::ofstream(dir / "other") << "#!/bin/sh\n";
    for (const char* name : {"main", "other"}) {
        std::filesystem::permissions(dir / name,
                                     std::filesystem::perms::owner_all,
                                     std::filesystem::perm_options::add);
    }
    std::ofstream(dir / "data") << "text\n"; // not executable
    const std::string main = (dir / "main").string();

    // the path is resolved, so a change of the directory does not hurt
    EXPECT_EQ(tiny::sibling_program(main.c_str(), "other"),
              std::filesystem::canonical(dir / "other").string());
    // the sibling is not there, or it can't be executed: PATH decides
    EXPECT_EQ(tiny::sibling_program(main.c_str(), "absent"), "absent");
    EXPECT_EQ(tiny::sibling_program(main.c_str(), "data"), "data");
    // started from PATH: argv[0] is a bare name
    EXPECT_EQ(tiny::sibling_program("tiny-no-such-program", "other"), "other");
    // started from PATH and found there: the sibling is next to it
    const std::string old_path =
            getenv("PATH") != nullptr ? getenv("PATH") : "";
    setenv("PATH", (dir.string() + ":" + old_path).c_str(), 1);
    EXPECT_EQ(tiny::sibling_program("main", "other"),
              std::filesystem::canonical(dir / "other").string());
    setenv("PATH", old_path.c_str(), 1);
    std::filesystem::remove_all(dir);
}

TEST(SpawnTest, the_exit_status_of_a_child_that_ended_is_kept)
{
    tiny::reap_children();
    const pid_t pid = tiny::spawn_shell("exit 3");
    ASSERT_GT(pid, 0);
    int status = 0;
    ASSERT_TRUE(wait_for([&] { return tiny::child_ended(pid, &status); }));
    EXPECT_TRUE(WIFEXITED(status));
    EXPECT_EQ(WEXITSTATUS(status), 3);
}

TEST(SpawnTest, a_child_that_ended_before_the_question_is_known)
{
    tiny::reap_children();
    const pid_t pid = tiny::spawn({"true"});
    ASSERT_GT(pid, 0);
    usleep(300000); // it has ended and has been collected long ago
    EXPECT_TRUE(tiny::child_ended(pid, nullptr));
}

TEST(SpawnTest, a_child_that_runs_has_not_ended)
{
    tiny::reap_children();
    // NetBSD loses a SIGKILL that comes while the child is still in exec, and
    // spawn() returns before that exec is over: the program says that it runs
    int output = -1;
    const pid_t pid = tiny::spawn_capture(
            {"/bin/sh", "-c", "echo; while :; do sleep 1; done"}, &output);
    ASSERT_GT(pid, 0);
    char byte = 0;
    const bool runs = wait_for([&] { return read(output, &byte, 1) == 1; });
    close(output);
    ASSERT_TRUE(runs);
    EXPECT_FALSE(tiny::child_ended(pid, nullptr));
    kill(pid, SIGKILL);
    int status = 0;
    ASSERT_TRUE(wait_for([&] { return tiny::child_ended(pid, &status); }));
    EXPECT_TRUE(WIFSIGNALED(status));
}

TEST(SpawnTest, a_pid_that_is_not_a_child_has_not_ended)
{
    EXPECT_FALSE(tiny::child_ended(0, nullptr));
    EXPECT_FALSE(tiny::child_ended(-1, nullptr));
    EXPECT_FALSE(tiny::child_ended(999999, nullptr));
}

TEST(SpawnTest, only_the_last_children_are_remembered)
{
    tiny::reap_children();
    const pid_t first = tiny::spawn({"true"});
    ASSERT_GT(first, 0);
    ASSERT_TRUE(wait_for([&] { return tiny::child_ended(first, nullptr); }));
    for (int i = 0; i < tiny::kept_statuses; ++i) {
        const pid_t pid = tiny::spawn({"true"});
        ASSERT_GT(pid, 0);
        ASSERT_TRUE(wait_for([&] { return tiny::child_ended(pid, nullptr); }));
    }
    EXPECT_FALSE(tiny::child_ended(first, nullptr)); // pushed out of the ring
}

TEST(SpawnTest, capture_gives_the_output_of_the_program)
{
    int fd = -1;
    const pid_t pid = tiny::spawn_capture({"sh", "-c", "printf hello"}, &fd);
    ASSERT_GT(pid, 0);
    ASSERT_GE(fd, 0);
    std::string text;
    EXPECT_TRUE(wait_for([&] {
        char buffer[64];
        const ssize_t n = read(fd, buffer, sizeof(buffer));
        if (n > 0) {
            text.append(buffer, static_cast<size_t>(n));
        }
        return n == 0; // the end of the file
    }));
    EXPECT_EQ(text, "hello");
    close(fd);
    waitpid(pid, nullptr, 0);
}

TEST(SpawnTest, capture_has_no_input_and_no_error_output)
{
    int fd = -1;
    const pid_t pid = tiny::spawn_capture(
            {"sh", "-c", "echo error >&2; cat; echo end"}, &fd);
    ASSERT_GT(pid, 0);
    std::string text;
    EXPECT_TRUE(wait_for([&] {
        char buffer[64];
        const ssize_t n = read(fd, buffer, sizeof(buffer));
        if (n > 0) {
            text.append(buffer, static_cast<size_t>(n));
        }
        return n == 0;
    }));
    EXPECT_EQ(text, "end\n"); // cat read /dev/null, the error is not here
    close(fd);
    waitpid(pid, nullptr, 0);
}

TEST(SpawnTest, capture_gives_the_program_the_input_that_was_asked_for)
{
    int fd = -1;
    const pid_t pid = tiny::spawn_capture({"cat"}, &fd, "secret\nsecond\n");
    ASSERT_GT(pid, 0);
    std::string text;
    EXPECT_TRUE(wait_for([&] {
        char buffer[64];
        const ssize_t n = read(fd, buffer, sizeof(buffer));
        if (n > 0) {
            text.append(buffer, static_cast<size_t>(n));
        }
        return n == 0;
    }));
    EXPECT_EQ(text, "secret\nsecond\n");
    close(fd);
    waitpid(pid, nullptr, 0);
}

TEST(SpawnTest, capture_refuses_an_input_that_does_not_fit_in_a_pipe)
{
    int fd = -2;
    errno = 0;
    EXPECT_EQ(tiny::spawn_capture({"cat"}, &fd, std::string(5000, 'x')), -1);
    EXPECT_EQ(errno, EMSGSIZE);
    EXPECT_EQ(fd, -2);
}

TEST(SpawnTest, capture_with_input_of_a_missing_program_fails_cleanly)
{
    int fd = -2;
    errno = 0;
    EXPECT_EQ(tiny::spawn_capture({"/nonexistent/tiny-program"}, &fd, "text"),
              -1);
    EXPECT_EQ(errno, ENOENT);
}

TEST(SpawnTest, capture_of_a_missing_program_fails_and_opens_nothing)
{
    int fd = -2;
    errno = 0;
    EXPECT_EQ(tiny::spawn_capture({"/nonexistent/tiny-program"}, &fd), -1);
    EXPECT_EQ(errno, ENOENT);
    EXPECT_EQ(fd, -2);
    EXPECT_EQ(tiny::spawn_capture({"true"}, nullptr), -1);
    EXPECT_EQ(errno, EINVAL);
}

#ifdef __linux__
TEST(SpawnTest, capture_gives_the_program_only_the_standard_descriptors)
{
    if (access("/proc/self/fd", R_OK) != 0) {
        GTEST_SKIP() << "no /proc";
    }
    int fd = -1;
    // a descriptor above 2 that is /dev/null would be the one that the child
    // used to redirect the standard input and error; the shell itself may
    // have one for the listing, which is not /dev/null
    const pid_t pid = tiny::spawn_capture(
            {"sh", "-c",
             "for f in /proc/$$/fd/*; do n=${f##*/}; "
             "[ \"$n\" -gt 2 ] && [ \"$(readlink \"$f\")\" = /dev/null ] "
             "&& echo leaked $n; done; echo done"},
            &fd);
    ASSERT_GT(pid, 0);
    std::string text;
    EXPECT_TRUE(wait_for([&] {
        char buffer[64];
        const ssize_t n = read(fd, buffer, sizeof(buffer));
        if (n > 0) {
            text.append(buffer, static_cast<size_t>(n));
        }
        return n == 0;
    }));
    EXPECT_EQ(text, "done\n"); // the one of /dev/null is closed
    close(fd);
    waitpid(pid, nullptr, 0);
}
#endif
