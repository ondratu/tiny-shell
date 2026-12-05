#pragma once

#include "demo/registry.h"
#include "timers.h"

namespace tiny::demo {

//! `sleep`; the timers must live as long as the registry is used
void add_core_commands(Registry& registry, tiny::Timers& timers);

} // namespace tiny::demo
