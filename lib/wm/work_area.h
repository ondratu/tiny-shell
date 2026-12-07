#pragma once

#include <X11/Xlib.h>

#include <limits>
#include <vector>

#include "widget.h"

namespace tiny::wm {

//! Where along an edge a strut is (pixels of the screen, both ends included)
struct Span {
    int start = 0;
    int end = std::numeric_limits<int>::max(); //!< the whole edge by default
};

//! Edges of the screen reserved by a dock (_NET_WM_STRUT_PARTIAL)
struct Struts {
    int left = 0;
    int right = 0;
    int top = 0;
    int bottom = 0;
    Span left_span;   //!< rows of the left strut
    Span right_span;  //!< rows of the right strut
    Span top_span;    //!< columns of the top strut
    Span bottom_span; //!< columns of the bottom strut

    Struts() = default;
    //! The whole edges
    Struts(int l, int r, int t, int b): left(l), right(r), top(t), bottom(b) {}
};

//! `_NET_WM_STRUT_PARTIAL` of a window, else `_NET_WM_STRUT`; zeros if none.
//! The plain strut reserves the whole edge; the partial one only the part
//! between its start and end, which matters for the monitors that the dock does
//! not reach.
Struts read_struts(::Window window);

//! The screen without the struts of the docks and of the panel
tiny::Rect compute_work_area(int screen_width, int screen_height,
                             const std::vector<Struts>& docks);

/**
 * @short The work area of one monitor: the monitor without the struts of the
 * docks that reach it.
 *
 * A strut is measured from the edge of the whole screen (`screen_width` x
 * `screen_height`, the root window), as `_NET_WM_STRUT` says: a top strut of 30
 * covers the monitors that start in the first 30 rows of the screen, a monitor
 * below another one is not touched by it.
 */
tiny::Rect compute_monitor_area(const tiny::Rect& monitor, int screen_width,
                                int screen_height,
                                const std::vector<Struts>& docks);

//! The area for the frames whose borders are drawn outside of them
tiny::Rect inner_area(const tiny::Rect& area, int border);

//! Shrink the frame to the area and move it inside. The frame does not get
//! smaller than `min_width` x `min_height` (the minimum size of the client):
//! in an area that is smaller than that it keeps the minimum and starts at the
//! top left corner of the area.
tiny::Rect fit_in_area(tiny::Rect frame, const tiny::Rect& area,
                       int min_width = 0, int min_height = 0);

} // namespace tiny::wm
