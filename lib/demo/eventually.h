#pragma once

#include <chrono>
#include <functional>

#include "timers.h"

namespace tiny::demo {

//! How often `eventually()` looks
constexpr std::chrono::milliseconds look_every{50};

/**
 * @short Wait until something holds: what others do takes its time.
 *
 * `check` is called every `look_every`, the first time after it, until it is
 * true or `limit` is over; then `finished` gets the answer. All that the two
 * use must live as long as the timers are run.
 */
void eventually(tiny::Timers& timers, std::function<bool()> check,
                std::function<void(bool held)> finished,
                std::chrono::milliseconds limit);

} // namespace tiny::demo
