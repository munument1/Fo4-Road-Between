#pragma once
#include <cstdint>
#include <optional>
#include <span>

namespace rbf::companion {
// Whether one of these NPCs follows the player, or anybody if none are given.
// Empty if that cannot be told.
using Following=std::optional<bool>(*)(std::span<const std::uint32_t>);
// Adds the "companion" scenario condition to the loaded RoadsBetweenFramework.dll.
// Returns null when both parts are in place, otherwise the reason nothing changed.
const char* install(void* framework,Following following) noexcept;
}
