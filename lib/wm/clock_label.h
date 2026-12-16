#pragma once

#include <chrono>
#include <ctime>
#include <functional>
#include <string>

#include "button.h"

namespace tiny::wm {

/**
 * @short The date and the time in the panel.
 *
 * The text is made by `strftime()` from the format, so the names of the days
 * and the order of the date follow `LC_TIME` (the program calls
 * `setlocale(LC_TIME, "")`). The width is fixed at the widest text that the
 * format makes in a year, so the clock does not move the other widgets. The
 * clock shows minutes: `update()` is called at the start of every minute. A
 * click tells where the dialog with the calendar opens.
 */
class ClockLabel : public tiny::LabelButton {
  public:
    using Clock = std::chrono::system_clock;

    explicit ClockLabel(const std::string& format);

    ~ClockLabel() override;

    void set_events(long mask = 0) override;

    //! The middle and the bottom of the clock in the root window, from the
    //! click
    std::function<void(int middle, int bottom)> on_open;

    //! Show the time `now` (nothing is drawn when the text is the same)
    void update(Clock::time_point now = Clock::now());

    //! The time in the format, in the local time zone
    static std::string format_time(const std::string& format, std::time_t time);

    //! The time to the start of the next minute (at least one millisecond)
    static std::chrono::milliseconds
    until_next_minute(Clock::time_point now = Clock::now());

  private:
    void clicked(const XEvent& e);

    std::string format;
};

} // namespace tiny::wm
