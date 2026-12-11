#pragma once

#include <X11/Xlib.h>

#include <functional>
#include <string>
#include <vector>

namespace tiny::wm {

/**
 * @short The special keys of the keyboard that the plugins take: the volume,
 * the brightness, the media.
 *
 * A key is grabbed on the root window without a modifier (Num Lock and Caps
 * Lock do not matter), so the press comes to the shell wherever the focus is.
 * Only the keys of the XF86 keysyms can be taken (`is_special`): the shortcuts
 * of the shell and the keys that type stay out of reach.
 *
 * A key that another program grabbed (`xbindkeys`, a daemon of a desktop) is
 * not taken from it: `add` fails. A key that the keyboard does not have now is
 * kept and grabbed when the mapping gets it (`regrab`).
 */
class KeyBindings {
  public:
    //! `repeat`: the key is held and this is a repeat of its press
    using Pressed = std::function<void(bool repeat)>;
    using Id = int; //!< 0 is no binding

    KeyBindings(::Display* display, ::Window root);
    ~KeyBindings();

    KeyBindings(const KeyBindings&) = delete;
    KeyBindings& operator=(const KeyBindings&) = delete;

    //! Whether the keysym is one of the special keys (XF86) that can be taken
    static bool is_special(KeySym keysym);

    //! The keysym of the name, also of a special key that an older Xlib does
    //! not know by name (the one of NetBSD 10 lacks XF86AudioMicMute);
    //! NoSymbol when it is unknown
    static KeySym keysym_of(const char* name);

    /**
     * @short Take the key; `pressed` is called on every press of it, and on
     * the repeats while it is held with `repeat` true.
     *
     * Returns the id for `remove`, or 0 and `error` when the key is not a
     * special one, another binding has it or another program grabbed it.
     */
    Id add(KeySym keysym, Pressed pressed, std::string& error);

    //! Give the key back; an id that is not there is ignored
    void remove(Id id);

    //! Call the function of the key of the event; false when no binding has it
    bool press(const XKeyEvent& event);

    //! A key was let go: its next press is not a repeat. X repeats a held key
    //! by a release and a press of the same time, or (with the detectable
    //! repeat of XKB) by presses only.
    void release(const XKeyEvent& event);

    //! The mapping of the keyboard changed: the keys are grabbed again
    void regrab();

  private:
    struct Binding {
        Id id = 0;
        KeySym keysym = NoSymbol;
        Pressed pressed;
        std::vector<KeyCode> codes; //!< the keys that are grabbed for it
    };

    //! The keys that type the keysym without a modifier
    std::vector<KeyCode> codes_of(KeySym keysym) const;
    //! Grab the keys of the binding; false (and nothing grabbed) when another
    //! program has one of them
    bool grab(Binding& binding);
    void ungrab(Binding& binding);

    ::Display* display;
    ::Window root;
    std::vector<Binding> bindings;
    Id next_id = 1;
    std::vector<KeyCode> held;      //!< the keys of the bindings that are down
    KeyCode released_code = 0;      //!< the key that was let go the last time
    Time released_at = CurrentTime; //!< and when
};

} // namespace tiny::wm
