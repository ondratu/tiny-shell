#pragma once

// A dbus-daemon of the test, with a configuration of its own, so that the
// tests never touch the bus of the user.

#include <poll.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include "fd_watch.h"
#include "timers.h"

class PrivateBus {
  public:
    PrivateBus()
    {
        char pattern[] = "/tmp/tiny-bus-XXXXXX";
        if (mkdtemp(pattern) == nullptr) {
            why = "no directory";
            return;
        }
        dir = pattern;
        const std::string config = dir + "/bus.conf";
        std::ofstream(config)
                << "<busconfig>\n"
                   "<type>session</type>\n"
                   "<listen>unix:path="
                << dir
                << "/socket</listen>\n"
                   "<auth>EXTERNAL</auth>\n"
                   "<policy context=\"default\">\n"
                   "<allow send_destination=\"*\" eavesdrop=\"true\"/>\n"
                   "<allow eavesdrop=\"true\"/>\n"
                   "<allow own=\"*\"/>\n"
                   "</policy>\n"
                   "</busconfig>\n";
        start(config);
    }

    ~PrivateBus()
    {
        stop();
        if (!dir.empty()) {
            // the daemon was killed; remove_all of OpenBSD keeps a socket
            unlink((dir + "/socket").c_str());
            std::error_code error;
            std::filesystem::remove_all(dir, error);
        }
    }

    PrivateBus(const PrivateBus&) = delete;
    PrivateBus& operator=(const PrivateBus&) = delete;

    bool running() const { return !bus_address.empty(); }
    const std::string& address() const { return bus_address; }
    const std::string& problem() const { return why; }

    void stop()
    {
        if (pid > 0) {
            kill(pid, SIGKILL);
            // the tests of the manager reap every child, so it may be gone
            waitpid(pid, nullptr, 0);
            pid = -1;
        }
    }

  private:
    void start(const std::string& config)
    {
        int out[2];
        if (pipe(out) != 0) {
            why = "no pipe";
            return;
        }
        const std::string option = "--config-file=" + config;
        pid = fork();
        if (pid == 0) {
            dup2(out[1], 1);
            close(out[0]);
            close(out[1]);
            execlp("dbus-daemon", "dbus-daemon", option.c_str(), "--nofork",
                   "--print-address=1", static_cast<char*>(nullptr));
            _exit(127);
        }
        close(out[1]);
        std::string line;
        pollfd ready = {out[0], POLLIN, 0};
        while (line.find('\n') == std::string::npos &&
               poll(&ready, 1, 5000) > 0) {
            char buffer[256];
            const ssize_t n = read(out[0], buffer, sizeof(buffer));
            if (n <= 0) {
                break;
            }
            line.append(buffer, static_cast<size_t>(n));
        }
        close(out[0]);
        const size_t end = line.find('\n');
        if (end == std::string::npos) {
            why = "dbus-daemon did not start";
            stop();
            return;
        }
        bus_address = line.substr(0, end);
    }

    std::string dir;
    std::string bus_address;
    std::string why;
    pid_t pid = -1;
};

//! The event loop until `done` or until two seconds passed; whether `done`
inline bool run_loop_until(tiny::Timers& timers, tiny::FdWatch& watches,
                           const std::function<bool()>& done)
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (!done()) {
        if (std::chrono::steady_clock::now() > end) {
            return false;
        }
        std::vector<pollfd> fds;
        std::vector<tiny::FdWatch::Id> ids;
        watches.prepare(fds, ids);
        int wait = timers.timeout_ms();
        if (wait < 0 || wait > 20) {
            wait = 20;
        }
        poll(fds.data(), tiny::poll_count(fds), wait);
        timers.run_due();
        watches.dispatch(fds, ids, 0);
    }
    return true;
}
