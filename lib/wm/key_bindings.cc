#include "wm/key_bindings.h"

#include <algorithm>
#include <cstring>
#include <utility>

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

KeySym KeyBindings::keysym_of(const char* name)
{
    const KeySym keysym = XStringToKeysym(name);
    if (keysym != NoSymbol) {
        return keysym;
    }
    // the values of X11/XF86keysym.h, which an old header may not have either
    static const std::pair<const char*, KeySym> newer[] = {
            {"XF86AudioMicMute", 0x1008FFB2},
    };
    for (const auto& [known, value] : newer) {
        if (std::strcmp(known, name) == 0) {
            return value;
        }
    }
    return NoSymbol;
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

bool KeyBindings::press(const XKeyEvent& event)
{
    // the locks and the group of the layout (bits 13 and 14) do not matter,
    // any other modifier is another shortcut
    constexpr unsigned int modifiers =
            ShiftMask | ControlMask | Mod1Mask | Mod3Mask | Mod4Mask | Mod5Mask;
    if ((event.state & modifiers) != 0) {
        return false;
    }
    const auto has_code = [&event](const Binding& b) {
        return std::find(b.codes.begin(), b.codes.end(), event.keycode) !=
               b.codes.end();
    };
    // the keysym of the key in the group in use, when two bindings share it
    // (the core mapping has the first two groups at 0 and 2); an event may
    // come without its display, so the one of the bindings is used
    XKeyEvent copy = event;
    copy.display = display;
    const unsigned int group = (event.state >> 13) & 3;
    const KeySym keysym = XLookupKeysym(&copy, group == 1 ? 2 : 0);
    auto found = std::find_if(bindings.begin(), bindings.end(),
                              [&](const Binding& b) {
                                  return b.keysym == keysym && has_code(b);
                              });
    if (found == bindings.end()) {
        found = std::find_if(bindings.begin(), bindings.end(), has_code);
    }
    if (found == bindings.end()) {
        return false;
    }
    const auto code = static_cast<KeyCode>(event.keycode);
    const bool down = std::find(held.begin(), held.end(), code) != held.end();
    const bool repeat =
            down || (code == released_code && event.time == released_at);
    if (!down) {
        held.push_back(code);
    }
    const Pressed pressed = found->pressed; // it may remove itself
    pressed(repeat);
    return true;
}

void KeyBindings::release(const XKeyEvent& event)
{
    const auto code = static_cast<KeyCode>(event.keycode);
    const auto it = std::find(held.begin(), held.end(), code);
    if (it == held.end()) {
        return;
    }
    held.erase(it);
    released_code = code;
    released_at = event.time;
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
        // one grab of a key serves all the bindings that have it (a keysym of
        // each group): it stays while another one needs it
        const bool shared = std::any_of(
                bindings.begin(), bindings.end(), [&](const Binding& other) {
                    return &other != &binding &&
                           std::find(other.codes.begin(), other.codes.end(),
                                     code) != other.codes.end();
                });
        if (!shared) {
            tiny::x_ungrab_key(display, code, 0, root);
            // a key that is given back while it is down: its release may go
            // elsewhere, so its next press is not taken for a repeat
            held.erase(std::remove(held.begin(), held.end(), code), held.end());
        }
    }
    binding.codes.clear();
}

} // namespace tiny::wm
