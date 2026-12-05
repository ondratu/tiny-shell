#pragma once

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <string>

#include "demo/loop.h"
#include "demo/registry.h"
#include "demo/wm_info.h"
#include "button.h"
#include "demo/demo_window.h"
#include "label.h"

namespace tiny::demo {

//! A dialog of tiny-demo: transient for its parent and, when asked, modal,
//! both said before it is shown, as ICCCM and EWMH want it. It blocks no input
//! itself: that is the work of the window manager.
class DialogWindow : public DemoWindow {
  public:
    //! `closer` is called when the button was clicked
    DialogWindow(tiny::Display& display, ::Window parent, bool modal,
                 std::function<void()> closer);

    bool is_modal() const { return modal; }

    void restyle() override;

  protected:
    void on_resize(int width, int height) override;
    void on_key(XKeyEvent& e) override;

  private:
    bool modal;
    tiny::Label text;
    tiny::LabelButton button;
};

/**
 * @short `dialog open` and `dialog close`.
 *
 * `dialog open` shows a dialog and waits for what the window manager does with
 * it: it has to take the window, keep it above its parent and, for a modal one,
 * keep the state. The event `dialog.closed` tells that a person or the window
 * manager closed it.
 */
class Dialogs {
  public:
    //! The loop must live longer
    Dialogs(Loop& loop, Emit emit);
    ~Dialogs();

    Dialogs(const Dialogs&) = delete;
    Dialogs& operator=(const Dialogs&) = delete;

    void add_commands(Registry& registry);

    //! The window that the dialogs are transient for
    void set_parent(::Window window) { parent = window; }

    //! The dialog of the name, null when it is not open
    const DialogWindow* find(const std::string& name) const;

    void restyle();

    //! How long `dialog open` waits for the window manager
    static constexpr std::chrono::milliseconds patience{2000};

  private:
    void open(const Args& args, const Done& done);
    void close(const Args& args, const Done& done);
    //! Remove the dialog that a person closed, from the loop
    void dismissed(const std::string& name, ::Window window);
    void erase(const std::string& name);
    //! What the window manager made of the dialog
    Result judge(const std::string& name, ::Window window) const;
    bool is_open(const std::string& name, ::Window window) const;

    Loop& loop;
    Emit emit;
    ::Window parent = None;
    std::map<std::string, std::unique_ptr<DialogWindow>> open_ones;
};

} // namespace tiny::demo
