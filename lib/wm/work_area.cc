#include "wm/work_area.h"

#include <X11/Xatom.h>

#include <algorithm>

#include "display.h"

namespace tiny::wm {

static bool read_cardinals(::Window window, Atom property, unsigned long count,
                           long* values)
{
    Atom type;
    int format;
    unsigned long items;
    unsigned long after;
    unsigned char* data = nullptr;
    if (XGetWindowProperty(tiny::get_display(), window, property, 0,
                           static_cast<long>(count), False, XA_CARDINAL, &type,
                           &format, &items, &after, &data) != Success ||
        data == nullptr) {
        return false;
    }
    const bool ok = format == 32 && items >= count;
    if (ok) {
        const auto* longs = reinterpret_cast<const long*>(data);
        std::copy(longs, longs + count, values);
    }
    XFree(data);
    return ok;
}

Struts read_struts(::Window window)
{
    const tiny::Display& dsp = tiny::get_display();
    long v[12] = {};
    const bool partial =
            read_cardinals(window, dsp._NET_WM_STRUT_PARTIAL, 12, v);
    if (!partial && !read_cardinals(window, dsp._NET_WM_STRUT, 4, v)) {
        return {};
    }
    const auto edge = [](long value) {
        return static_cast<int>(std::clamp(value, 0L, 65535L));
    };
    Struts rv;
    rv.left = edge(v[0]);
    rv.right = edge(v[1]);
    rv.top = edge(v[2]);
    rv.bottom = edge(v[3]);
    if (partial) {
        // an end before the start, or no range at all (both zero, as docks that
        // do not know the field leave it), means the whole edge
        const auto span = [](long start, long end) {
            Span range;
            if (end >= start && end > 0) {
                range.start = static_cast<int>(std::clamp(start, 0L, 1L << 30));
                range.end = static_cast<int>(std::clamp(end, 0L, 1L << 30));
            }
            return range;
        };
        rv.left_span = span(v[4], v[5]);
        rv.right_span = span(v[6], v[7]);
        rv.top_span = span(v[8], v[9]);
        rv.bottom_span = span(v[10], v[11]);
    }
    return rv;
}

tiny::Rect compute_work_area(int screen_width, int screen_height,
                             const std::vector<Struts>& docks)
{
    return compute_monitor_area({0, 0, screen_width, screen_height},
                                screen_width, screen_height, docks);
}

tiny::Rect compute_monitor_area(const tiny::Rect& monitor, int screen_width,
                                int screen_height,
                                const std::vector<Struts>& docks)
{
    int left = 0;
    int right = 0;
    int top = 0;
    int bottom = 0;
    // does the strut along an edge reach the monitor (its rows or columns)
    const auto reaches = [](const Span& span, int first, int size) {
        return span.start <= first + size - 1 && span.end >= first;
    };
    for (const Struts& s : docks) {
        // the part of the strip along an edge of the screen that is on the
        // monitor
        if (reaches(s.left_span, monitor.y, monitor.height)) {
            left = std::max(left, s.left - monitor.x);
        }
        if (reaches(s.top_span, monitor.x, monitor.width)) {
            top = std::max(top, s.top - monitor.y);
        }
        if (reaches(s.right_span, monitor.y, monitor.height)) {
            right = std::max(right, monitor.x + monitor.width -
                                            (screen_width - s.right));
        }
        if (reaches(s.bottom_span, monitor.x, monitor.width)) {
            bottom = std::max(bottom, monitor.y + monitor.height -
                                              (screen_height - s.bottom));
        }
    }
    // the docks cannot take the whole monitor
    top = std::min(top, std::max(monitor.height - 1, 0));
    bottom = std::min(bottom, std::max(monitor.height - top - 1, 0));
    left = std::min(left, std::max(monitor.width - 1, 0));
    right = std::min(right, std::max(monitor.width - left - 1, 0));
    return {monitor.x + left, monitor.y + top, monitor.width - left - right,
            monitor.height - top - bottom};
}

tiny::Rect inner_area(const tiny::Rect& area, int border)
{
    return {area.x + border, area.y + border,
            std::max(area.width - 2 * border, 1),
            std::max(area.height - 2 * border, 1)};
}

tiny::Rect fit_in_area(tiny::Rect frame, const tiny::Rect& area, int min_width,
                       int min_height)
{
    // the client cannot work under its minimum, the rest sticks out
    frame.width = std::min(frame.width, std::max(area.width, min_width));
    frame.height = std::min(frame.height, std::max(area.height, min_height));
    frame.x = std::clamp(frame.x, area.x,
                         area.x + std::max(area.width - frame.width, 0));
    frame.y = std::clamp(frame.y, area.y,
                         area.y + std::max(area.height - frame.height, 0));
    return frame;
}

} // namespace tiny::wm
