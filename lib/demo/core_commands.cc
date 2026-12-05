#include "demo/core_commands.h"

#include <chrono>
#include <cstdlib>
#include <optional>

namespace tiny::demo {

namespace {

constexpr double longest_sleep = 3600;

} // namespace

namespace {

//! The time that the text means; nothing for what is none
std::optional<std::chrono::milliseconds> seconds_of(const std::string& text)
{
    char* end = nullptr;
    const double seconds = std::strtod(text.c_str(), &end);
    // "nan" is in no range, so it is refused too
    const bool valid = !text.empty() && *end == '\0' && seconds >= 0 &&
                       seconds <= longest_sleep;
    if (!valid) {
        return std::nullopt;
    }
    return std::chrono::milliseconds(static_cast<long>(seconds * 1000));
}

} // namespace

void add_core_commands(Registry& registry, tiny::Timers& timers)
{
    registry.add({"sleep",
                  "Wait, the events go on meanwhile",
                  {{"seconds", "0 to 3600, also with a fraction", true, true}},
                  [&timers](const Args& args, const Done& done) {
                      timers.after(*seconds_of(args.get("seconds")),
                                   [done] { done(Result::ok()); });
                  },
                  [](const Args& args) {
                      const std::string text = args.get("seconds");
                      return seconds_of(text)
                                     ? std::string()
                                     : "'" + text + "' is no number of seconds";
                  }});
}

} // namespace tiny::demo
