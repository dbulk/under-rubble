#pragma once

#include "paths.hpp"
#include "world.hpp"

#include <cstdint>

// Whether a place is lit, or dark. Nothing keeps it: it's worked out from the land when someone starts to
// work there, so changing the land costs nothing.

namespace core {

// First guesses. LIGHT_REACH in src/light.ts has to say the same as the first.
inline constexpr std::int32_t lightReach = 8; // open tiles from a torch or the sky, by the shortest way
inline constexpr std::uint32_t darkness =
    50; // how many percent longer work takes in the dark, but for making a way
inline constexpr std::uint32_t lightWorth = 40; // ticks a torch has to save someone before they put one up

/** Whether there's a torch or open sky within reach, through tiles that aren't solid */
bool isLit(World& world, Point at);

}
