#pragma once

#include <functional>

#include "style.h"
#include "timers.h"
#include "wm/config.h"

namespace tiny::wm {

/**
 * @short Changes the style of the theme with the time of day (`[theme] style =
 * auto`).
 *
 * While it follows the time it looks at the clock every minute and calls
 * `apply` when the style that fits the time is another than the one before.
 * So a style that was chosen by hand stays until the next change of the
 * time (the dawn or the dusk), and a clock that jumps (a suspend) is caught
 * up at the next look.
 */
class DayNight {
  public:
    //! `now` gives the minutes after 0:00 (`local_minutes`), `apply` changes
    //! the style, `current` tells which one is in use
    DayNight(Timers& timers, std::function<void(Variant)> apply,
             std::function<Variant()> current,
             std::function<int()> now = local_minutes);
    ~DayNight();

    DayNight(const DayNight&) = delete;
    DayNight& operator=(const DayNight&) = delete;

    //! The times that the light style is between; kept for `follow()`
    void set_times(int light_from, int light_to);

    //! Follow the time from now on, and apply the style that fits it
    void follow();

    //! Stop following, the style stays as it is
    void stop();

    bool following() const { return timer != 0; }

  private:
    void look();
    Variant fits() const;

    Timers& timers;
    std::function<void(Variant)> apply;
    std::function<Variant()> current;
    std::function<int()> now;
    Config times; //!< only light_from and light_to are used
    Variant last = Variant::Dark;
    Timers::Id timer = 0;
};

} // namespace tiny::wm
