#pragma once

#include <X11/Xlib.h>

#include <string>
#include <vector>

namespace tiny::demo {

/**
 * @short Catches the errors of X while it lives.
 *
 * Windows of others may be gone at any time, and the handler of Xlib ends the
 * program on the `BadWindow` that follows.
 */
class XErrorTrap {
  public:
    explicit XErrorTrap(::Display* display);
    ~XErrorTrap();

    XErrorTrap(const XErrorTrap&) = delete;
    XErrorTrap& operator=(const XErrorTrap&) = delete;

    //! Whether there was an error so far (it waits for the server)
    bool failed() const;

  private:
    ::Display* display;
    XErrorHandler old;
    int before;
};

//! A property of 32 bit items of the type; empty when it is not there, has
//! another type or the window is gone
std::vector<unsigned long> get_longs(::Display* display, ::Window window,
                                     Atom property, Atom type);

//! A property of bytes of the type (a text), "" like `get_longs()`
std::string get_text(::Display* display, ::Window window, Atom property,
                     Atom type);

//! "" for an atom that is none
std::string atom_name(::Display* display, Atom atom);

} // namespace tiny::demo
