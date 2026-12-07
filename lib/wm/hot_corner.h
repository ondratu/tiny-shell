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

    /// The pointer came into the corner
    tiny::Signal on_reach;

  private:
    void on_enter_notify(const XEvent& e);
};

} // namespace tiny::wm
