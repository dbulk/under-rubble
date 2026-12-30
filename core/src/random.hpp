#pragma once

#include <cstdint>

namespace core {

/** What a random number is for, so that two uses at the same place don't get the same one. Never renumber. */
enum class Purpose : std::uint8_t {
  hills = 1,
  caves,
  openness,
  layers,
  coal,
  copper,
  iron,
  trees,
  starts,
  falling, // how much fruit comes down with a tree
  growing,
  needs,
  fruit,
  towers, // how wide and high a pair is, and the like
  crops,
  wild,  // where grain grows by itself
  fields // how wide one is
};

/** SplitMix64's mixing: every bit of the result depends on every bit given */
constexpr std::uint64_t mix(std::uint64_t z) {
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EB;
  return z ^ (z >> 31);
}

/**
 * The random number for a place, which is always the same one. There is no stream of them to be used up,
 * so it doesn't matter what is worked out first.
 */
constexpr std::uint64_t roll(std::uint64_t seed, Purpose purpose, std::int32_t x, std::int32_t y,
                             std::uint32_t turn = 0) {
  constexpr std::uint64_t step = 0x9E3779B97F4A7C15;
  const auto place = std::uint64_t{static_cast<std::uint32_t>(y)} << 32 | static_cast<std::uint32_t>(x);
  std::uint64_t z = mix(seed + step * static_cast<std::uint64_t>(purpose));
  z = mix((z ^ place) + step);
  return mix(z + step * (std::uint64_t{turn} + 1));
}

/** Turns a roll into a number from 0 up to, not including, `limit` */
constexpr std::int32_t below(std::uint64_t rolled, std::int32_t limit) {
  return static_cast<std::int32_t>(((rolled >> 32) * static_cast<std::uint64_t>(limit)) >> 32);
}

}
