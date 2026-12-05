#pragma once

// The features of tiny-demo that talk D-Bus, on a bus without a daemon.

#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

#include "fake_bus.h"
#include "demo/registry.h"
#include "demo/session_bus.h"

class DemoBusTest : public ::testing::Test {
  protected:
    using Message = tiny::dbus::Message;
    using Value = tiny::dbus::Value;
    using Result = tiny::demo::Result;
    using Outcome = tiny::demo::Outcome;

    tiny::demo::Emit emitter()
    {
        return [this](const std::string& event, const tiny::demo::Json& data) {
            events.push_back(tiny::demo::event_line(event, data));
        };
    }

    //! Run a command and serve the bus; the result is the next of `results`
    void start(const std::string& command)
    {
        registry.run(command, [this](const Result& result) {
            results.push_back(result);
        });
        daemon.pump();
    }

    //! The result of a command that is done at once
    Result run(const std::string& command)
    {
        const size_t before = results.size();
        start(command);
        if (results.size() != before + 1) {
            ADD_FAILURE() << "no result: " << command;
            return Result::error("none");
        }
        return results.back();
    }

    //! The timers that are due after `time`, and what follows
    void later(std::chrono::milliseconds time)
    {
        timers.run_due(tiny::Timers::Clock::now() + time);
        daemon.pump();
    }

    tiny::Timers timers;
    FakeDaemon daemon;
    tiny::demo::SessionBus session{
            [this](std::string&) { return daemon.connect(timers); }};
    tiny::demo::Registry registry;
    std::vector<Result> results;
    std::vector<std::string> events;
};
