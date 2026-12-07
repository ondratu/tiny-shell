#pragma once

#include "widget.h"

namespace tiny::wm {

/**
 * @short An invisible pixel in the top left corner of the screen that reacts
 * when the pointer reaches it.
 *
 * It is an input only window and draws nothing. A pointer that comes with a
 * button held (a window dragged to the corner, a selection) does not count.
 */
class HotCorner : public tiny::Widget {
  public:
    HotCorner();
    ~HotCorner() override;

    void set_events(long mask = 0) override;

    /**
     * @short Call it after the corner was mapped, moved or raised.
     *
     * The server then sends an Enter event when the pointer rests in the
     * corner, though it did not move. The corner ignores it (and reacts again
     * after the pointer has left it).
     */
    void settle();

    /// The pointer came into the corner
    tiny::Signal on_reach;

  private:
    void on_enter_notify(const XEvent& e);
    void on_leave_notify(const XEvent& e);

    bool armed = true; //!< the next arrival of the pointer counts
};

} // namespace tiny::wm
