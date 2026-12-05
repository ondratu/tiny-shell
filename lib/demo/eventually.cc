#include "demo/eventually.h"

#include <utility>

namespace tiny::demo {

void eventually(tiny::Timers& timers, std::function<bool()> check,
                std::function<void(bool held)> finished,
                std::chrono::milliseconds limit)
{
    const auto again = [&timers, check = std::move(check),
                        finished = std::move(finished), limit]() {
        if (check()) {
            finished(true);
        } else if (limit <= look_every) {
            finished(false);
        } else {
            eventually(timers, check, finished, limit - look_every);
        }
    };
    timers.after(look_every, again);
}

} // namespace tiny::demo
