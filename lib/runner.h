#pragma once

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <sys/types.h>
#include <vector>

#include "fd_watch.h"
#include "timers.h"

namespace tiny {

//! What a program that `Runner` ran wrote and how it ended
struct RunResult {
    bool ok = false;        //!< it ended with the status 0
    int status = -1;        //!< the exit status, -1 when a signal ended it
    bool timed_out = false; //!< it did not end in time and was killed
    bool truncated = false; //!< it wrote more than the limit, the rest is lost
    std::string output;     //!< its standard output
};

/**
 * @short Run programs in the event loop and collect their output.
 *
 * `run()` returns at once; the program is read by the event loop (`FdWatch`),
 * so a slow program (a network request, a mixer that hangs) never blocks the
 * shell. The function gets the result when the program ends, or when the time
 * is up and the program (with the processes of its session) is killed.
 * `watch()` runs one that goes on, a monitor, and gives its lines as they come.
 * Without a shell: the arguments are not interpreted.
 */
class Runner {
  public:
    using Done = std::function<void(const RunResult&)>;
    using Line = std::function<void(const std::string&)>;

    //! A line of a watched program that is longer is dropped
    static constexpr size_t max_line = 4096;

    struct Options {
        std::chrono::milliseconds timeout{30000};
        size_t max_output = size_t{1024} * 1024; //!< bytes kept from the output
        std::string input; //!< what the program reads (4096 bytes at most)
    };

    Runner(Timers& timers, FdWatch& watches);

    //! Kills the programs that still run; their functions are not called
    ~Runner();

    Runner(const Runner&) = delete;
    Runner& operator=(const Runner&) = delete;

    /**
     * @short Start `argv[0]` (searched in PATH).
     *
     * False, with errno set, when it can't be started; `done` is not called
     * then. Otherwise `done` is called later, from the loop.
     */
    bool run(const std::vector<std::string>& argv, Done done,
             const Options& options);
    bool run(const std::vector<std::string>& argv, Done done);

    /**
     * @short Start `argv[0]` and call `line` for every line that it writes.
     *
     * The program has no time limit: it runs until it ends, `stop()` or the
     * end of the runner kills it. `done` is called when it ends by itself
     * (also when it only closes its output, it is killed then); its `output`
     * is empty. The functions may call `stop()` and destroy the runner.
     *
     * The number for `stop()`, or 0 with errno set when it can't be started.
     */
    unsigned long watch(const std::vector<std::string>& argv, Line line,
                        Done done);

    //! Kill a program of `watch()`; none of its functions is called any more
    void stop(unsigned long id);

    //! The programs that run now
    size_t running() const { return jobs.size(); }

    //! Kill all of them, no function is called
    void cancel_all();

  private:
    struct Job {
        pid_t pid = -1;
        int fd = -1;
        FdWatch::Id watch = 0;
        Timers::Id timer = 0; //!< the time limit
        Timers::Id retry = 0; //!< the next look at the status of the program
        bool eof = false;
        Options options;
        RunResult result;
        Done done;
        Line line;             //!< set for a program of `watch()`
        std::string partial;   //!< its line that has not ended yet
        bool too_long = false; //!< the rest of a dropped line is skipped
    };

    void on_readable(unsigned long id);
    //! The lines in `data`, given to the function of the job
    static void deliver(const std::shared_ptr<Job>& job, const char* data,
                        size_t size);
    void on_timeout(unsigned long id);
    void finish(unsigned long id);
    void discard(Job& job);

    Timers& timers;
    FdWatch& watches;
    unsigned long next_id = 1;
    //! Shared only to tell whether a function of a job has removed it
    std::map<unsigned long, std::shared_ptr<Job>> jobs;
};

} // namespace tiny
