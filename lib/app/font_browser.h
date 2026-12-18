#pragma once

#include <cstddef>
#include <string>
#include <optional>
#include <utility>
#include <vector>

#include "text_field.h"
#include "widget.h"

namespace tiny::app {

/**
 * @short What the font viewer shows and where, without any drawing.
 *
 * Three views. The overview has a search field at the top (the typing goes to
 * it; only the families that have the text in their name show) and a grid of cells, one for every font family, in
 * a column count that fits the width of the window; the cells scroll. The
 * detail is the specimen of one family under a header with a button back and
 * a button Info; the specimen scrolls. The info is the information about the
 * family (the files, the languages, the designer, the license) under the
 * header "‹ Fonts ‹ Family": a click on Fonts goes to the overview, a click on
 * the family goes back to the specimen. The owner (`tiny-fonts`) tells the size of the window,
 * the height of the specimen (it depends on the metrics of the font, which
 * the browser does not know) and the input; it asks for the rectangles to
 * draw. All the numbers are in pixels.
 *
 * A click is a press and a release on the same thing, so a press that moves
 * away before the release does nothing.
 */
class FontBrowser {
  public:
    enum class View { Overview, Detail, Info };

    enum class Key {
        Left,
        Right,
        Up,
        Down,
        PageUp,
        PageDown,
        Home,
        End,
        Return,
        Back, //!< backspace
        Escape,
        Info //!< the key I
    };

    //! The sizes of the parts, in pixels at the scale 1; `dpi` is 96 times the
    //! scale (or the `Xft.dpi` of the display)
    struct Metrics {
        int cell_width = 220;
        int cell_height = 190;
        int margin = 12;            //!< around the cells and the lines
        int preview = 120;          //!< the size of "Aa" in a cell
        int preview_baseline = 135; //!< from the top of a cell
        int name_size = 13;         //!< the font of the names and the header
        int name_baseline = 170;    //!< from the top of a cell
        int header = 40;            //!< the height of the header of the detail
        int search = 44;            //!< the height of the search field bar
        int back_width = 110;       //!< the width of the back button
        int info_width = 90;        //!< the width of the button Info
        int charset_size = 28;      //!< the lines of the letters and the digits
        int line_gap = 8;           //!< between the lines of the specimen
        double dpi = 96; //!< turns the points of the specimen to pixels

        //! Every size multiplied by the factor and rounded
        static Metrics scaled(double factor);

        //! The window at the start shows this many cells, but no more than
        //! the screen has room for (the height: three quarters of it)
        int start_width(int screen_width) const;
        int start_height(int screen_height) const;

        //! The least size of the window: one column of cells
        int min_width() const { return cell_width + 2 * margin; }
        int min_height() const { return cell_height; }
    };

    //! A line of the specimen: a text in the family at a size
    struct Line {
        std::string text;
        int size = 0;
    };

    /**
     * The lines of the specimen: the small letters, the capitals, the digits
     * and the signs, then one sentence at 6, 9, 12, 15, 18, 24, 48 and 96
     * points: 8, 12, 16, 20, 24, 32, 64 and 128 pixels at 96 dpi.
     */
    static std::vector<Line> specimen(const Metrics& metrics);

    /**
     * The key of the browser that a key of the keyboard (an X keysym) is, if
     * any. `i` is the button Info, in the detail only: in the overview it is a
     * letter of the search.
     */
    static std::optional<Key> key_for(unsigned long keysym, View view);

    FontBrowser(std::vector<std::string> families, const Metrics& metrics);

    /// The size of the window; the scrolling is kept inside of the content.
    void resize(int width, int height);

    /// The height of the whole specimen or, in the info, of the whole text
    /// (the lines and the margins).
    void set_detail_height(int height);

    View view() const { return view_; }

    const std::vector<std::string>& families() const { return families_; }

    size_t selected() const { return selected_; }

    /// The selected family, empty when there is none.
    const std::string& family() const;

    int scroll() const { return scroll_; }

    int content_height() const;

    /// Where the scrolling area starts: under the header (the search field in
    /// the overview, the breadcrumbs in the detail and the info).
    int top() const
    {
        return view_ == View::Overview ? metrics_.search : metrics_.header;
    }

    /// The search field of the overview.
    Rect search_rect() const;

    /// The text of the search and its cursor.
    const TextField& search_field() const { return search_; }

    /// Typed text (UTF-8) goes to the search of the overview; true when the
    /// list changed.
    bool type(const std::string& typed);

    /// The height of the scrolling area.
    int view_height() const;

    size_t columns() const { return columns_; }

    /// The cell of a family in the coordinates of the window (scrolled).
    Rect cell_rect(size_t index) const;

    /// The cells that show: from the first one to the one after the last.
    std::pair<size_t, size_t> visible_cells() const;

    /// The cell at the point, or the count of families when there is none.
    size_t cell_at(int x, int y) const;

    /// The button back ("‹ Fonts") in the header of the detail and the info.
    Rect back_rect() const;

    /// The name of the family in the header of the info ("‹ Family"): it goes
    /// back to the specimen.
    Rect crumb_rect() const;

    /// The button Info at the right end of the header of the detail.
    Rect info_rect() const;

    /// A button went down at the point.
    void press(int x, int y);

    /// The button went up; opens the cell or goes back when it is the one
    /// that was pressed. True when something changed.
    bool release(int x, int y);

    /// The wheel by notches, positive goes down; true when something changed.
    bool wheel(int notches);

    /// A key; true when something changed.
    bool key(Key key);

    /// Show the detail of a family (nothing for an index out of the list).
    void open(size_t index);

    /// One step back: the info returns to the specimen, the specimen to the
    /// overview, at the place where it was left.
    void back();

    /// Show the information about the family of the specimen.
    void show_info();

  private:
    int max_scroll() const;
    bool scroll_to(int position);
    bool move_selection(size_t index);
    size_t target_at(int x, int y) const;
    int step() const;
    int grid_left() const;

    void search();

    std::vector<std::string> all_;      //!< every family
    std::vector<std::string> families_; //!< the ones that match the search
    TextField search_;
    Metrics metrics_;
    View view_ = View::Overview;
    int width_ = 1;
    int height_ = 1;
    size_t columns_ = 1;
    size_t selected_ = 0;
    int scroll_ = 0;
    int overview_scroll_ = 0;
    int detail_height_ = 0;
    int info_height_ = 0;
    int detail_scroll_ = 0; //!< of the specimen, while the info shows
    size_t pressed_;
};

} // namespace tiny::app
