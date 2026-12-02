#include "wm/sleep_request.h"

namespace tiny::wm {

void SleepRequest::begin(Clock::time_point now)
{
    deadline = now + lock_timeout;
    locked_at.reset();
    was_covered = false;
}

void SleepRequest::cancel()
{
    deadline.reset();
    locked_at.reset();
}

SleepRequest::Step SleepRequest::check(Lock lock, Clock::time_point now)
{
    if (!pending()) {
        return Step::Wait;
    }
    if (lock == Lock::Failed) {
        cancel();
        return Step::Abort;
    }
    if (lock == Lock::Starting) {
        locked_at.reset(); // a lock that crashed and starts again
        if (now >= deadline.value_or(now)) {
            cancel();
            return Step::Abort;
        }
        return Step::Wait;
    }
    if (lock == Lock::Covering) {
        was_covered = true;
    } else if (was_covered ||
               now > deadline.value_or(now) - lock_timeout + returned_limit) {
        cancel(); // unlocked again: not to sleep with an open desktop
        return Step::Abort;
    }
    if (!locked_at) {
        locked_at = now;
    }
    if (now - locked_at.value_or(now) < settle) {
        return Step::Wait;
    }
    cancel();
    return Step::Sleep;
}

} // namespace tiny::wm
