#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <X11/Xft/Xft.h>

#include "widget.h"
#include "wm/symbolic_icons.h"

namespace tiny::plugin {

/**
 * @short One channel of a mixer in the window of a plugin: a vertical slider
 * with its name above, and below it the value, a slider of the balance and a
 * button that mutes it.
 */
struct PopupFader {
    std::string id; //!< what the window knows it by; the label when empty
    std::string label;
    //! Said in a small window over the name while the pointer is on it
    std::string tooltip;
    double level = 0; //!< from 0 to 1
    //! From -1 (only the left) over 0 to 1 (only the right); none: no slider
    std::optional<double> balance;
    bool muted = false;
    bool dim = false; //!< shown weaker, and nothing happens on it
    //! A line parts the column from the one before it
    bool divider = false;
    //! The icon of the mute button; empty for the speaker
    std::string icon;
    //! The icon of the button while it is muted; empty: `icon` struck through
    std::string muted_icon;
    //! The numbers that the plugin is told with a change (the plugin keeps the
    //! functions); -1: the control is not there, a level without one is only
    //! shown
    int on_level = -1;
    int on_balance = -1;
    int on_mute = -1;
    int on_label = -1; //!< a click on the name; the name has an arrow then

    const std::string& key() const { return id.empty() ? label : id; }
};

//! The parts of a fader that the pointer and the keys can come to; `Row` is
//! none of them (a row of text)
enum class FaderPart { Row, Level, Balance, Mute, Label };

//! Where the parts of a fader are in the content of a window; a part that it
//! does not have is empty
struct FaderPlace {
    Rect column{0, 0, 0, 0};
    Rect label{0, 0, 0, 0};
    Rect level{0, 0, 0, 0};
    Rect value{0, 0, 0, 0};
    Rect balance{0, 0, 0, 0};
    Rect mute{0, 0, 0, 0};
    //! The line before the column: upright beside it, or across the faders
    //! when the column starts a new line of them
    Rect divider{0, 0, 0, 0};

    const Rect& part(FaderPart which) const;
};

//! The widest line of columns, however wide the window may be
constexpr int fader_columns = 6;

//! The sizes that the faders are laid out with
struct FaderSizes {
    int line = 0;      //!< the height of a line of the text
    int column = 0;    //!< the width of a column
    int track = 0;     //!< the height of the vertical slider
    int icon_size = 0; //!< of the mute button
    int divider = 0;   //!< the room for a line between two columns
};

//! The sizes from the height of a line and the width of a short name
FaderSizes fader_sizes(int line, int icon_size, int name_width);

/**
 * @short The places of the faders of one section, in columns from the left to
 * the right, as many in a line as `width` holds, the group in the middle.
 *
 * The first line starts at `top`; `*height` gets the height of all of them.
 * The lines are aligned at the left of the widest one.
 */
std::vector<FaderPlace> place_faders(const std::vector<PopupFader>& faders,
                                     const FaderSizes& sizes, int left,
                                     int width, int top, int* height);

//! The level (0 to 1, in whole percents) at `y` of the vertical slider
double level_at(const Rect& slider, int knob, int y);

//! The balance (-1 to 1, in steps of 0.02) at `x` of the horizontal slider;
//! near the middle it is the middle
double balance_at(const Rect& slider, int line, int x);

//! The y of the knob of the vertical slider at `level`
int knob_y(const Rect& slider, int knob, double level);

//! The x of the knob of the balance at `balance`
int balance_x(const Rect& slider, int line, double balance);

//! "45%"
std::string percent_text(double level);

//! What a fader is drawn with
struct FaderPaint {
    ::Display* display = nullptr;
    Drawable target = None;
    Picture picture = None; //!< of the target, for the icons; may be None
    XftDraw* draw = nullptr;
    XftFont* font = nullptr;
    wm::SymbolicIcons* icons = nullptr; //!< may be null
    uint32_t fg = 0;
    uint32_t bg = 0;
};

//! Draw the fader at its place, moved down by `offset`; `lit` is the part
//! that has the keys
void paint_fader(const FaderPaint& with, const PopupFader& fader,
                 const FaderPlace& place, int offset, FaderPart lit);

} // namespace tiny::plugin
