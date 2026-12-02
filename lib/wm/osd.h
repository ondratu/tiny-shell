#pragma once

#include <chrono>
#include <optional>
#include <string>

#include "timers.h"
#include "widget.h"
#include "wm/symbolic_icons.h"

namespace tiny::wm {

//! What the on-screen display shows: an icon, a level and a text
struct OsdContent {
    std::string icon;            //!< a symbolic icon, may be empty
    std::string icon_under;      //!< drawn first and dimmed, may be empty
    std::optional<double> level; //!< the bar, from 0 to 1; none: no bar
    std::string text;            //!< after the bar, or beside the icon
};

//! The places of the parts of the display, from its size
struct OsdLayout {
    int width = 0;
    int height = 0;
    int icon_x = 0;
    int icon_size = 0;
    int bar_x = 0;
    int bar_width = 0; //!< 0: there is no bar
    int bar_height = 0;
    int text_x = 0;
};

//! The layout for a panel as high as `panel`; `text` is the width of the text
OsdLayout osd_layout(const OsdContent& content, int panel, int text);

//! The top left corner of a display of the size at the bottom of `area`, in
//! the middle of it
tiny::Rect osd_place(const tiny::Rect& area, int width, int height, int margin);

//! The filled part of a bar `width` wide at `level`
int osd_filled(int width, double level);

/**
 * @short The on-screen display: a pill at the bottom of the screen with an
 * icon and a level (the volume), which goes away by itself.
 *
 * It takes neither the focus nor the pointer (the clicks go to what is under
 * it where the server has the SHAPE extension), and a new call changes what it
 * shows and starts its time again. Whoever restacks the windows raises it
 * (`raise()`) to keep it over them. A text that does not fit in the area is
 * shortened.
 */
class Osd : public tiny::Widget {
  public:
    static constexpr std::chrono::milliseconds default_time{1500};

    //! The timers and the icons (which may be null) must live longer
    Osd(Timers& timers, SymbolicIcons* icons);

    ~Osd() override;

    void realize(::Window root, int x = 0, int y = 0) override;

    int get_border() const override { return 0; }

    /**
     * @short Show `content` at the bottom of `area` (in the coordinates of the
     * root window) for `time`. The display must be realized.
     */
    void show(const OsdContent& content, const tiny::Rect& area,
              std::chrono::milliseconds time = default_time);

    //! Take it away now
    void hide();

    //! Over all the windows again, when it is shown
    void raise();

    const OsdContent& get_content() const { return shown; }
    const OsdLayout& placed() const { return layout; }

  private:
    void shape();
    //! Draw into the background of the window, so the server repaints it and
    //! a change does not flicker
    void draw();

    Timers& timers;
    SymbolicIcons* icons;
    Timers::Id timer = 0;
    OsdContent shown;
    OsdLayout layout;
};

} // namespace tiny::wm
