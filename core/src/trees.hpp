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

/** The one of those that has fruit in it, when there is some. It's too high to reach, and falls from there.
 */
inline constexpr Leaf fruiting{1, 0};

// How many tiles of trunk a tree has
inline constexpr std::int32_t shortest = 3;
inline constexpr std::int32_t tallest = 6;
constexpr std::int32_t tallFrom(std::uint64_t rolled) {
  return shortest + below(rolled, tallest - shortest + 1);
}

/** Columns away that people can see a tree from */
inline constexpr std::int32_t farthestTree = 128;

/** Columns to each side of them that people see what others have built, and go by when they build */
inline constexpr std::int32_t lookAround = farthestTree;

/** Columns to each tree in the land as it's made */
inline constexpr std::int32_t treeEvery = 8;

/** Columns from one tree to the next, at least, so that they share no leaves */
inline constexpr std::int32_t treesApart = 3;

/** How many ticks a fruit planted at a tick takes to become a tree: from 3 to 5 minutes, so that a wood
 * doesn't come up all at once. A first guess, to be tuned. */
constexpr std::uint32_t growsIn(std::uint64_t seed, std::int32_t x, std::int32_t y, std::uint32_t tick) {
  constexpr std::uint32_t least = 3600;
  constexpr std::int32_t more = 2400;
  return least + static_cast<std::uint32_t>(below(roll(seed, Purpose::growing, x, y, tick), more + 1));
}

/** How many fruit lie under a tree before no more fall. A tree that nobody has touched has that many, and a
 * ripe one over them, so nothing happens to it until someone takes some. */
inline constexpr std::uint32_t mostUnder = 2;

/** How many ticks it takes from a tick for fruit to come where there are only leaves, and then as long again
 * until it falls: from 5 to 7 minutes for both. A first guess, to be tuned. Someone living on fruit is hungry
 * again in under half that, so a tree feeds not quite half a person. */
constexpr std::uint32_t ripensIn(std::uint64_t seed, std::int32_t x, std::int32_t y, std::uint32_t tick) {
  constexpr std::uint32_t least = 3000;
  constexpr std::int32_t more = 1200;
  return least + static_cast<std::uint32_t>(below(roll(seed, Purpose::fruit, x, y, tick), more + 1));
}

/** How many fruit fall when a tree is cut at a tick, with any ripe one besides: one or two, so there's always
 * one to plant. A first guess, to be tuned. */
constexpr std::uint32_t fallsFrom(std::uint64_t seed, std::int32_t x, std::int32_t y, std::uint32_t tick) {
  return 1 + static_cast<std::uint32_t>(below(roll(seed, Purpose::falling, x, y, tick), 2));
}

}
