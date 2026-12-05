#pragma once

// The properties that a window manager of EWMH writes, written by hand: the
// tests have no window manager. Include helpers.h first.

#include <X11/Xatom.h>

#include <string>
#include <vector>

#include "display.h"

class EwmhStandIn {
  public:
    explicit EwmhStandIn(const std::vector<std::string>& supported):
        check(XCreateSimpleWindow(tiny::get_display(), root_window(), 0, 0, 1,
                                  1, 0, 0, 0))
    {
        const tiny::Display& atoms = tiny::get_display();
        set(root_window(), atoms._NET_SUPPORTING_WM_CHECK, XA_WINDOW, {check});
        set(check, atoms._NET_SUPPORTING_WM_CHECK, XA_WINDOW, {check});
        std::vector<::Window> list;
        list.reserve(supported.size());
        for (const std::string& name : supported) {
            list.push_back(XInternAtom(atoms, name.c_str(), False));
        }
        set(root_window(), atoms._NET_SUPPORTED, XA_ATOM, list);
    }

    ~EwmhStandIn()
    {
        const tiny::Display& atoms = tiny::get_display();
        for (const Atom property :
             {atoms._NET_SUPPORTING_WM_CHECK, atoms._NET_SUPPORTED,
              atoms._NET_CLIENT_LIST_STACKING, atoms._NET_ACTIVE_WINDOW}) {
            XDeleteProperty(atoms, root_window(), property);
        }
        XDestroyWindow(atoms, check);
    }

    EwmhStandIn(const EwmhStandIn&) = delete;
    EwmhStandIn& operator=(const EwmhStandIn&) = delete;

    //! `_NET_CLIENT_LIST_STACKING`, the bottom one first
    void stack(const std::vector<::Window>& windows) const
    {
        set(root_window(), tiny::get_display()._NET_CLIENT_LIST_STACKING,
            XA_WINDOW, windows);
    }

    void activate(::Window window) const
    {
        set(root_window(), tiny::get_display()._NET_ACTIVE_WINDOW, XA_WINDOW,
            {window});
    }

  private:
    //! Atoms and windows are both `unsigned long`, as Xlib wants the values
    static void set(::Window window, Atom property, Atom type,
                    const std::vector<::Window>& values)
    {
        XChangeProperty(tiny::get_display(), window, property, type, 32,
                        PropModeReplace,
                        reinterpret_cast<const unsigned char*>(values.data()),
                        static_cast<int>(values.size()));
    }

    ::Window check;
};
