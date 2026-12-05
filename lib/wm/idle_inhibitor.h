#pragma once

#include <functional>

namespace tiny::wm {

/**
 * @short Programs that ask to keep the display on while they do something the
 * user watches, a video for one.
 *
 * It is `ScreenSaverService`, the `org.freedesktop.ScreenSaver` of the session
 * bus. The manager knows only this, so a build without D-Bus links none of it.
 */
class IdleInhibitor {
  public:
    IdleInhibitor() = default;
    virtual ~IdleInhibitor() = default;

    IdleInhibitor(const IdleInhibitor&) = delete;
    IdleInhibitor& operator=(const IdleInhibitor&) = delete;

    //! Whether at least one program asks for it now
    virtual bool inhibited() const = 0;

    //! `inhibited()` changed; not called from the destructor
    std::function<void()> on_changed;
};

} // namespace tiny::wm
