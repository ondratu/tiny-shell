#pragma once

#include <memory>
#include <string>
#include <vector>

#include "button.h"
#include "container.h"
#include "label.h"

namespace tiny::wm {

//! The window of the button `»`: what has no room in the panel
class OverflowList : public tiny::Popover {
  public:
    OverflowList();

    ~OverflowList() override;

    //! The lines under the title; the list is closed when they change
    void set_lines(const std::vector<std::string>& lines_arg);

    const std::vector<std::string>& get_lines() const { return lines; }

    //! Open the list under the middle of a button, within `width` from `left`
    void open_under(int middle, int top, int left, int width_arg);

  private:
    //! Make the labels of the title and of the lines
    void fill();

    std::vector<std::string> lines;
    std::vector<std::unique_ptr<tiny::Label>> labels;
};

/**
 * @short The button `»` of the panel: not all widgets have room in it. A
 * click lists the ones that are not shown.
 */
class OverflowButton : public tiny::LabelButton {
  public:
    OverflowButton();

    ~OverflowButton() override;

    void realize(::Window parent_arg, int x = 0, int y = 0) override;

    //! Also the list, which is not inside the panel
    void restyle() override;

    //! Where the panel is: the list stays in it
    void set_area(int left, int width);

    OverflowList list;

  private:
    void open_list(const XEvent& e);

    int area_left = 0;
    int area_width = 0;
};

} // namespace tiny::wm
