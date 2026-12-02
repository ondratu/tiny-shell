#pragma once

#include <chrono>
#include <optional>

namespace tiny::wm {

/**
 * @short Suspend or hibernate that waits for the screen to be locked.
 *
 * The computer must not wake up with an open desktop, so the command runs only
 * when the lock covers the screen. This is the decision without X: the owner
 * starts the lock, calls `begin()` and then `check()` every now and then.
 */
class SleepRequest {
  public:
    using Clock = std::chrono::steady_clock;

    //! What is known of the lock
    enum class Lock {
        Starting, //!< it runs, the screen is not covered
        Covering, //!< a lock holds the screen
        //! the command ended with 0 and nothing covers the screen: a locker
        //! that goes on alone, or the user has unlocked it
        Returned,
        Failed, //!< it could not lock the screen
    };

    enum class Step {
        Wait,  //!< ask again
        Sleep, //!< run the command now
        Abort, //!< the screen is not locked: the computer stays awake
    };

    //! How long the lock may take (the check of the password comes first)
    static constexpr std::chrono::seconds lock_timeout{15};
    //! How long the screen has to stay locked before the computer sleeps: it
    //! is drawn then, and a `tiny-lock` that can't get the keyboard (it tries
    //! for 2 s, its end is seen 0.5 s later) has given up
    static constexpr std::chrono::milliseconds settle{3000};
    //! A command that ends with 0 later than this was a lock that has been
    //! unlocked, not a program that only asks for the lock
    static constexpr std::chrono::seconds returned_limit{5};

    void begin(Clock::time_point now = Clock::now());

    bool pending() const { return deadline.has_value(); }

    void cancel();

    //! The next step; after `Sleep` or `Abort` nothing is pending
    Step check(Lock lock, Clock::time_point now = Clock::now());

  private:
    std::optional<Clock::time_point> deadline;
    std::optional<Clock::time_point> locked_at;
    bool was_covered = false; //!< the screen has been locked once
};

/**
 * @short A sleep that the shell did not start (a closed lid, another
 * program) waits for the screen lock.
 *
 * logind waits only a few seconds for the shell (`InhibitDelayMaxSec`, 5 s by
 * default) and then the computer sleeps whatever happens, so this decides only
 * how early it may: the sooner the screen is locked, the better. The decision
 * is made without X, like the one of `SleepRequest`.
 */
class SleepDelay {
  public:
    using Clock = SleepRequest::Clock;

    //! The longest wait, below the default of logind
    static constexpr std::chrono::milliseconds limit{4500};
    //! How long the screen is covered before it counts: the lock draws
    static constexpr std::chrono::milliseconds drawn{500};

    //! `keyboard_taken`: another program held the keyboard before the lock was
    //! started, so a covered screen proves nothing and the lock gets its time
    void begin(bool keyboard_taken, Clock::time_point now = Clock::now());

    bool pending() const { return deadline.has_value(); }

    void cancel();

    //! Whether the computer may sleep now; nothing is pending after true
    bool check(SleepRequest::Lock lock, Clock::time_point now = Clock::now());

  private:
    std::optional<Clock::time_point> deadline;
    std::optional<Clock::time_point> covered_at;
    bool trust_cover = true;
};

} // namespace tiny::wm
