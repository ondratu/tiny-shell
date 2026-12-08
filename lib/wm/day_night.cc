#include "wm/day_night.h"

#include <chrono>
#include <utility>

namespace tiny::wm {

DayNight::DayNight(Timers& timers_, std::function<void(Variant)> apply_,
                   std::function<Variant()> current_,
                   std::function<int()> now_):
    timers(timers_),
    apply(std::move(apply_)),
    current(std::move(current_)),
    now(std::move(now_))
{}

DayNight::~DayNight()
{
    stop();
}

void DayNight::set_times(int light_from, int light_to)
{
    times.light_from = light_from;
    times.light_to = light_to;
}

Variant DayNight::fits() const
{
    return style_at(times, now());
}

void DayNight::follow()
{
    stop();
    last = fits();
    if (current() != last) {
        apply(last);
    }
    timer = timers.every(std::chrono::minutes(1), [this] { look(); });
}

void DayNight::stop()
{
    if (timer != 0) {
        timers.cancel(timer);
        timer = 0;
    }
}

void DayNight::look()
{
    const Variant variant = fits();
    if (variant != last) { // the dawn or the dusk, not a style set by hand
        last = variant;
        apply(variant);
    }
}

} // namespace tiny::wm
