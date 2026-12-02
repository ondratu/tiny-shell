#pragma once

// logind on the bus of fake_bus.h: it answers the questions and hands out
// delay locks that the test can look at.

#include <poll.h>
#include <unistd.h>

#include <memory>
#include <string>
#include <vector>

#include "dbus/value.h"
#include "fake_bus.h"

class FakeLogind {
  public:
    static constexpr const char* name = "org.freedesktop.login1";
    static constexpr const char* owner = ":1.2";
    static constexpr const char* path = "/org/freedesktop/login1";
    static constexpr const char* manager = "org.freedesktop.login1.Manager";
    static constexpr const char* session_path =
            "/org/freedesktop/login1/session/_31";

    explicit FakeLogind(FakeDaemon& daemon_arg): daemon(daemon_arg)
    {
        using Value = tiny::dbus::Value;
        daemon.owners[name] = owner;
        for (const char* member : {"CanReboot", "CanPowerOff", "CanSuspend"}) {
            daemon.answer(member, {Value::string("yes")});
        }
        daemon.answer("CanHibernate", {Value::string("na")});
        daemon.answer("GetSession", {Value::object_path(session_path)});
        daemon.answer("GetSessionByPID", {Value::object_path(session_path)});
        daemon.on("Inhibit", [this](const tiny::dbus::Message& call) {
            int ends[2] = {-1, -1};
            if (pipe(ends) != 0) {
                return tiny::dbus::Message::error_to(call, "a.b.No", "no pipe");
            }
            delays.push_back(ends[0]);
            return tiny::dbus::Message::reply_to(
                    call,
                    {Value::descriptor(
                            std::make_shared<const tiny::dbus::Descriptor>(
                                    ends[1]))});
        });
    }

    ~FakeLogind()
    {
        for (const int fd : delays) {
            close(fd);
        }
    }

    FakeLogind(const FakeLogind&) = delete;
    FakeLogind& operator=(const FakeLogind&) = delete;

    //! The shell gave back the delay lock number `index`
    bool released(size_t index) const
    {
        pollfd end = {delays.at(index), POLLIN, 0};
        return poll(&end, 1, 0) == 1 && (end.revents & POLLHUP) != 0;
    }

    //! `PrepareForSleep` of logind
    void sleep(bool going) const
    {
        daemon.signal(owner, path, manager, "PrepareForSleep",
                      {tiny::dbus::Value::boolean(going)});
    }

    //! `loginctl lock-session`
    void lock_session() const
    {
        daemon.signal(owner, session_path, "org.freedesktop.login1.Session",
                      "Lock");
    }

    std::vector<int> delays; //!< the read ends of the delay locks

  private:
    FakeDaemon& daemon;
};
