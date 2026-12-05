#pragma once

#include <cstdint>
#include <functional>
#include <vector>

namespace tiny::demo {

//! The menu of a status icon of tiny-demo, the same for both protocols
struct TrayMenu {
    static constexpr int say_hello = 1;
    static constexpr int separator = 2;
    static constexpr int checked = 3;
    static constexpr int remove = 4;

    bool is_checked = false;

    //! "" for the separator and what is no entry
    static const char* label(int id);
    static bool is_entry(int id) { return id >= say_hello && id <= remove; }
};

//! The picture of the status icons, a ring on a transparent square, as
//! 0xAARRGGBB row by row
std::vector<uint32_t> tray_picture(int size);

} // namespace tiny::demo
