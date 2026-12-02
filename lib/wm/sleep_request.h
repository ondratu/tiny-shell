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

} // namespace tiny::wm
