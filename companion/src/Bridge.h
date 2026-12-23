#pragma once
#include <optional>

namespace rbf::companion {
// Whether anyone follows the player. Empty if that cannot be told.
using Following=std::optional<bool>(*)();
// Adds the "companion" scenario condition to the loaded RoadsBetweenFramework.dll.
// Returns null when both parts are in place, otherwise the reason nothing changed.
const char* install(void* framework,Following following) noexcept;
}
