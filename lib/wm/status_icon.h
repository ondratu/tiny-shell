#pragma once

#include <optional>
#include <string>
#include <vector>

#include "image/image.h"
#include "wm/status_item.h"
#include "wm/symbolic_icons.h"
#include "xdg/icon_theme.h"

namespace tiny::wm {

/**
 * @short The file of an icon that a program names.
 *
 * An absolute path is the file itself. A name is looked for in `theme_path`
 * (the `IconThemePath` of the item: files right in it, or a theme), then in
 * `theme`, there also as a symbolic icon. Empty when there is none; a name
 * with a slash in it that is not a path is not looked for.
 */
std::string status_icon_file(const std::string& name,
                             const std::string& theme_path,
                             const xdg::IconTheme& theme, int size);

/**
 * @short The picture of an item, `size` pixels on its longer side.
 *
 * The named icon wins over the pixels of the item; while the item asks for
 * attention its attention icon is taken, the normal one when there is none.
 * A symbolic icon gets the color `text` (0xRRGGBB). When nothing of it can
 * be shown it is the generic icon of an application, nothing without that too.
 */
std::optional<image::Image> status_icon_image(const StatusItem& item, int size,
                                              const xdg::IconTheme& theme,
                                              const SymbolicIcons& symbols,
                                              unsigned long text);

} // namespace tiny::wm
