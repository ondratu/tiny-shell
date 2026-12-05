#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "dbus/message.h"

namespace tiny::demo {

/**
 * @short The standard interfaces of an object that tiny-demo exports with one
 * interface of its own: `Introspectable` and `Properties` (read only).
 *
 * Nothing for a call of another interface.
 */
std::optional<tiny::dbus::Message>
answer_object(const tiny::dbus::Message& call, const std::string& interface,
              const std::string& introspection,
              const std::vector<std::pair<std::string, tiny::dbus::Value>>&
                      properties);

} // namespace tiny::demo
