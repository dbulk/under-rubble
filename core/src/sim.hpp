#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace core {

/** SplitMix64. The same seed gives the same numbers in every build, which <random> doesn't promise. */
class Random {
public:
  explicit Random(std::uint64_t seed) : state(seed) {}
  std::uint64_t next();
  /** From 0 up to, not including, `limit` */
  std::uint32_t below(std::uint32_t limit);

private:
  std::uint64_t state;
};

/** A stand-in for the world, to prove the tools: one digger wandering a small square of earth. */
class Sim {
public:
  static constexpr std::uint32_t size = 64;

  explicit Sim(std::uint64_t seed);
  void tick();
  /** The order there is so far: moves the digger. Off the edge does nothing. */
  void place(std::uint32_t x, std::uint32_t y);

  /** Everything the next tick depends on, as one number */
  [[nodiscard]] std::uint64_t hash() const;
  [[nodiscard]] std::span<const std::uint8_t> tiles() const { return ground; }

private:
  Random random;
  std::uint64_t ticks = 0;
  std::uint32_t x = size / 2;
  std::uint32_t y = size / 2;
  std::vector<std::uint8_t> ground;
};

}
