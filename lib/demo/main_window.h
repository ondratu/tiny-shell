#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "button.h"
#include "demo/demo_window.h"
#include "demo/registry.h"
#include "display.h"
#include "label.h"
#include "switch.h"

namespace tiny::demo {

//! A row of the main window: a feature with its controls
struct Row {
    //! A button that runs a command
    struct Action {
        std::string label;
        std::string command;
    };
    //! A switch that runs a command for each of its states
    struct Toggle {
        std::string on;
        std::string off;
        std::function<bool()> is_on; //!< the state of the feature
    };

    std::string title;
    std::vector<Action> actions;
    std::optional<Toggle> toggle;
    //! The events whose name starts with this are shown in the row; "" none
    std::string events;
    //! Of those only the ones whose data has this text; "" all
    std::string marked;
};

/**
 * @short The window of tiny-demo: one row for every feature, with its controls
 * and the last result or event, which is also shown below in more lines. The
 * controls run the same commands as the scripts.
 */
class MainWindow : public DemoWindow {
  public:
    //! Runs a command, as `Registry::run()` does
    using Run =
            std::function<void(const std::string& command, const Done& done)>;

    MainWindow(tiny::Display& display, std::vector<Row> rows, Run run);
    ~MainWindow() override;

    //! Show the event in the row of its feature
    void tell(const std::string& event, const Json& data);

    //! Put the switches as the features are; one whose command still waits is
    //! left alone
    void sync();

    void restyle() override;

    //! The text of the last result or event of the row, the whole one
    const std::string& status(size_t row) const;
    //! What is shown below the rows
    const std::string& get_detail() const { return detail; }
    //! The switch of the row, null when it has none
    tiny::Switch* toggle(size_t row);
    //! The button of the action of the row, null when there is none
    tiny::LabelButton* button(size_t row, size_t action);

  protected:
    void paint() override;
    void on_resize(int width, int height) override;

  private:
    struct Shown {
        Row row;
        std::unique_ptr<tiny::Label> title;
        std::vector<std::unique_ptr<tiny::LabelButton>> buttons;
        std::unique_ptr<tiny::Switch> toggle;
        std::unique_ptr<tiny::Label> status;
        std::string text; //!< of the status, not cut
        int waiting = 0;  //!< commands of the row
    };

    void build(size_t index);
    void start(size_t index, const std::string& command);
    //! Put the text into the status of the row, cut to its width
    void show_status(Shown& one);
    void show_detail(const std::string& text);

    std::vector<Shown> shown;
    Run run;
    std::string detail;
};

} // namespace tiny::demo
