#include "demo/x_props.h"

#include <X11/Xutil.h>

#include <cstring>

namespace tiny::demo {

namespace {

int errors = 0;

int count_error(::Display*, XErrorEvent*)
{
    ++errors;
    return 0;
}

//! More than any property that is read here
constexpr long most_longs = 1L << 16;

//! `use` gets the data of a property that has the type and the format
template <typename Use>
void read_property(::Display* display, ::Window window, Atom property,
                   Atom type, int format, Use use)
{
    const XErrorTrap trap(display);
    Atom actual = None;
    int actual_format = 0;
    unsigned long count = 0;
    unsigned long rest = 0;
    unsigned char* data = nullptr;
    if (XGetWindowProperty(display, window, property, 0, most_longs, False,
                           type, &actual, &actual_format, &count, &rest,
                           &data) == Success &&
        actual == type && actual_format == format && data != nullptr) {
        use(data, count);
    }
    if (data != nullptr) {
        XFree(data);
    }
}

} // namespace

XErrorTrap::XErrorTrap(::Display* display_arg): display(display_arg)
{
    XSync(display, False); // the errors of what was sent before are not ours
    old = XSetErrorHandler(count_error);
    before = errors;
}

XErrorTrap::~XErrorTrap()
{
    XSync(display, False);
    XSetErrorHandler(old);
}

bool XErrorTrap::failed() const
{
    XSync(display, False);
    return errors != before;
}

std::vector<unsigned long> get_longs(::Display* display, ::Window window,
                                     Atom property, Atom type)
{
    std::vector<unsigned long> rv;
    read_property(display, window, property, type, 32,
                  [&rv](const unsigned char* data, unsigned long count) {
                      if (count == 0) {
                          return; // memcpy wants no null pointer
                      }
                      // Xlib gives items of 32 bits as `long`
                      rv.resize(count);
                      std::memcpy(rv.data(), data,
                                  count * sizeof(unsigned long));
                  });
    return rv;
}

std::string get_text(::Display* display, ::Window window, Atom property,
                     Atom type)
{
    std::string rv;
    read_property(display, window, property, type, 8,
                  [&rv](const unsigned char* data, unsigned long count) {
                      rv.assign(reinterpret_cast<const char*>(data), count);
                  });
    return rv;
}

std::string atom_name(::Display* display, Atom atom)
{
    const XErrorTrap trap(display);
    char* name = atom == None ? nullptr : XGetAtomName(display, atom);
    if (name == nullptr) {
        return {};
    }
    const std::string rv = name;
    XFree(name);
    return rv;
}

} // namespace tiny::demo
