#pragma once

#include "random.hpp"

#include <cstdint>

namespace core {

// Grain, which is both what people eat and what they plant. Someone living on it is hungry again in 5
// minutes, so with one of each harvest planted again, a column of it feeds about two people. The numbers are
// first guesses, to be tuned.

/** How many grain a ripe plant gives, with the one to plant again */
inline constexpr std::uint32_t harvest = 4;

/** How many ticks grain planted at a tick takes to ripen: from 7 to 8 minutes, so that a field doesn't come
 * up all at once */
constexpr std::uint32_t ripeIn(std::uint64_t seed, std::int32_t x, std::int32_t y, std::uint32_t tick) {
  constexpr std::uint32_t least = 8400;
  constexpr std::int32_t more = 1200;
  return least + static_cast<std::uint32_t>(below(roll(seed, Purpose::crops, x, y, tick), more + 1));
}

/** How many people 100 columns of field feed, which is what farmers go by to tell how many they need. It's
 * what was measured, with the time that ripe grain waits for someone. */
inline constexpr std::uint32_t feeds = 170;
/** How much more than everyone eats they aim for, in percent, so that a steady town slowly fills its chest.
 * Dave chose that there's some, and this much is a first guess. */
inline constexpr std::uint32_t toSpare = 25;

/** Columns to look for more in when someone gets seed, which is the rest of the patch they're at */
inline constexpr std::int32_t samePatch = 8;

/** Wild grain, which is where the first seed comes from: in every other stretch of so many columns there's a
 * patch of a few, side by side */
inline constexpr std::int32_t wildEvery = 64;
inline constexpr std::int32_t wildWide = 3;
inline constexpr std::int32_t wildFrom = 8; // columns from the middle, where the chest is

}
