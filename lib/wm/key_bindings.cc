#include "wm/key_bindings.h"

#include <algorithm>

#include "object.h"
#include "x_util.h"

namespace tiny::wm {

namespace {

// The XF86 keysyms (X11/XF86keysym.h): the keys of the volume, the
// brightness, the media, the programs
constexpr KeySym first_special = 0x1008FF00;
constexpr KeySym last_special = 0x1008FFFF;

//! Set by the handler of the errors while the keys are grabbed
bool grab_failed = false;

int note_grab_error(::Display*, XErrorEvent*)
{
    grab_failed = true; // BadAccess: another program has the key
    return 0;
}

} // namespace

KeyBindings::KeyBindings(::Display* display_arg, ::Window root_arg):
    display(display_arg), root(root_arg)
{}

KeyBindings::~KeyBindings()
{
    for (Binding& binding : bindings) {
        ungrab(binding);
    }
}

bool KeyBindings::is_special(KeySym keysym)
{
    return keysym >= first_special && keysym <= last_special;
}

KeyBindings::Id KeyBindings::add(KeySym keysym, Pressed pressed,
                                 std::string& error)
{
    if (!is_special(keysym)) {
        error = "not a special key";
        return 0;
    }
    const auto taken = std::find_if(
            bindings.begin(), bindings.end(),
            [keysym](const Binding& b) { return b.keysym == keysym; });
    if (taken != bindings.end()) {
        error = "another plugin has the key";
        return 0;
    }
    Binding binding;
    binding.keysym = keysym;
    binding.pressed = std::move(pressed);
    if (!grab(binding)) {
        error = "another program has the key";
        return 0;
    }
    binding.id = next_id++;
    bindings.push_back(std::move(binding));
    return bindings.back().id;
}

void KeyBindings::remove(Id id)
{
    const auto it = std::find_if(bindings.begin(), bindings.end(),
                                 [id](const Binding& b) { return b.id == id; });
    if (it == bindings.end()) {
        return;
    }
    ungrab(*it);
    bindings.erase(it);
}

bool KeyBindings::press(const XKeyEvent& event) const
{
    // the locks do not matter, any other modifier is another shortcut
    if ((event.state & ~static_cast<unsigned int>(LockMask | Mod2Mask)) != 0) {
        return false;
    }
    const auto found = std::find_if(
            bindings.begin(), bindings.end(), [&event](const Binding& b) {
                return std::find(b.codes.begin(), b.codes.end(),
                                 event.keycode) != b.codes.end();
            });
    if (found == bindings.end()) {
        return false;
    }
    const Pressed pressed = found->pressed; // it may remove itself
    pressed();
    return true;
}

void KeyBindings::regrab()
{
    for (Binding& binding : bindings) {
        ungrab(binding);
        if (!grab(binding)) {
            tiny::error("Another program has the key %s now",
                        XKeysymToString(binding.keysym));
        }
    }
}

std::vector<KeyCode> KeyBindings::codes_of(KeySym keysym) const
{
    std::vector<KeyCode> codes;
    int first = 0;
    int last = 0;
    XDisplayKeycodes(display, &first, &last);
    int per_key = 0;
    KeySym* map = XGetKeyboardMapping(display, static_cast<KeyCode>(first),
                                      last - first + 1, &per_key);
    if (map == nullptr) {
        return codes;
    }
    // the first level of the first two groups (the core mapping has them at
    // 0 and 2): a key that needs Shift for the keysym is another key
    for (int code = first; code <= last; ++code) {
        for (int i = 0; i < per_key && i < 4; i += 2) {
            if (map[(code - first) * per_key + i] == keysym) {
                codes.push_back(static_cast<KeyCode>(code));
                break;
            }
        }
    }
    XFree(map);
    return codes;
}

bool KeyBindings::grab(Binding& binding)
{
    binding.codes = codes_of(binding.keysym);
    if (binding.codes.empty()) {
        return true; // not on the keyboard now; grabbed when it comes
    }
    XSync(display, False); // the errors of before are not ours
    grab_failed = false;
    const XErrorHandler previous = XSetErrorHandler(note_grab_error);
    for (const KeyCode code : binding.codes) {
        tiny::x_grab_key(display, code, 0, root);
    }
    XSync(display, False);
    XSetErrorHandler(previous);
    if (grab_failed) { // the grabs that did succeed are given back
        ungrab(binding);
        return false;
    }
    return true;
}

void KeyBindings::ungrab(Binding& binding)
{
    for (const KeyCode code : binding.codes) {
        tiny::x_ungrab_key(display, code, 0, root);
    }
    binding.codes.clear();
}

} // namespace tiny::wm
