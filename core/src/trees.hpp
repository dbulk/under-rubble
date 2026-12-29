#pragma once

#include "random.hpp"

#include <array>
#include <cstdint>

namespace core {

/** A tile of leaves, from the top of the trunk */
struct Leaf {
  std::int32_t across;
  std::int32_t down;
};

/** The leaves of every tree. They go only one tile out, and trees are 3 apart, so no two trees share any. */
inline constexpr std::array<Leaf, 8> crown{
    {{0, -2}, {-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {1, 1}}};

/** The one of those that has fruit in it, when there is some */
inline constexpr Leaf fruiting{1, 0};

// How many tiles of trunk a tree has
inline constexpr std::int32_t shortest = 3;
inline constexpr std::int32_t tallest = 6;
constexpr std::int32_t tallFrom(std::uint64_t rolled) {
  return shortest + below(rolled, tallest - shortest + 1);
}

/** Columns away that people can see a tree from */
inline constexpr std::int32_t farthestTree = 128;

/** Columns from one tree to the next, at least, so that they share no leaves */
inline constexpr std::int32_t treesApart = 3;

/** How many ticks a sapling planted at a tick takes to grow: from 3 to 5 minutes, so that a wood doesn't
 * come up all at once. A first guess, to be tuned. */
constexpr std::uint32_t growsIn(std::uint64_t seed, std::int32_t x, std::int32_t y, std::uint32_t tick) {
  constexpr std::uint32_t least = 3600;
  constexpr std::int32_t more = 2400;
  return least + static_cast<std::uint32_t>(below(roll(seed, Purpose::growing, x, y, tick), more + 1));
}

/** How many ticks until there's fruit again on a tree that was picked at a tick, or that has just grown: from
 * 5 to 7 minutes. A first guess, to be tuned. Someone living on fruit is hungry again in about 5. */
constexpr std::uint32_t fruitIn(std::uint64_t seed, std::int32_t x, std::int32_t y, std::uint32_t tick) {
  constexpr std::uint32_t least = 6000;
  constexpr std::int32_t more = 2400;
  return least + static_cast<std::uint32_t>(below(roll(seed, Purpose::fruit, x, y, tick), more + 1));
}

/** How many saplings fall when a tree is cut at a tick: none, one or two, and 1.1 on average, so that a wood
 * that's replanted grows slowly. A first guess, to be tuned. */
constexpr std::uint32_t saplingsFrom(std::uint64_t seed, std::int32_t x, std::int32_t y, std::uint32_t tick) {
  const auto rolled = below(roll(seed, Purpose::saplings, x, y, tick), 10);
  return rolled < 2 ? 0 : rolled < 7 ? 1 : 2;
}

}
