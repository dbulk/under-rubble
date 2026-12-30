#pragma once

#include "tiles.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace core {

/** Goes in saves, as a new generator doesn't make the same land. Raise it whenever what it makes changes. */
inline constexpr std::uint32_t generatorVersion = 5;

/** From here down there is only bedrock. 0 is the average height of the ground, and y goes down. */
inline constexpr std::int32_t bottom = 4096;

/** A rectangle of tiles, row by row */
struct Land {
  std::vector<Tile> front;
  /** The wall behind, or air for open sky */
  std::vector<Tile> back;
  /** Where fruit lies under a tree, as x and y */
  std::vector<std::array<std::int32_t, 2>> fallen;
};

/** How far under the ground there starts to be some of what's in it, for those who go looking for it. It says
 * nothing of where. */
std::int32_t shallowest(Tile what);

/** The first row of ground in a column */
std::int32_t surface(std::uint64_t seed, std::int32_t x);

/**
 * Makes any rectangle of the world, as it was before anyone touched it. Each tile depends only on the seed
 * and where it is, so rectangles always agree where they meet or overlap.
 */
Land generate(std::uint64_t seed, std::int32_t left, std::int32_t top, std::int32_t wide, std::int32_t tall);

}
