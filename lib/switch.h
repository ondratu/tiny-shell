#pragma once

#include "button.h"

namespace tiny {

/**
 * @short A switch of two states: a knob that stands at the right when it is
 * on.
 *
 * A click of the left button turns it over, unless it is disabled; it fires
 * `on_toggle` and not `on_click`. The colors are the ones of the style, the
 * track of a switch that is on has the color of the focused entry. It should be
 * about twice as wide as high.
 */
class Switch : public Button {
  public:
    Switch(int width, int height);

    ~Switch() override;

    void set_events(long mask = 0) override;

    bool is_on() const { return on; }

    //! Turn it from the program; `on_toggle` is not called
    void set_on(bool value);

    //! A click turned it over; `is_on()` is the new state. The function may
    //! destroy the switch.
    Signal on_toggle;

  protected:
    void on_enter_notify(const XEvent& e, void* data) override;
    void on_leave_notify(const XEvent& e, void* data) override;
    void on_button_release(const XEvent& e, void* data) override;
    virtual void on_expose(const XEvent& e, void* data);

  private:
    void redraw();

    bool on = false;
};

} // namespace tiny
