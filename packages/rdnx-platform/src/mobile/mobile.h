#pragma once

#include <cstdint>

namespace dnx::platform {
// Convert a native touch timestamp to the input clock used by the game.
std::uint64_t touchTimestamp(std::uint64_t timestamp);
} // namespace dnx::platform
