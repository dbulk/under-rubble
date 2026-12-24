#include "sim.hpp"

#include <algorithm>

namespace core {

std::uint64_t Random::next() {
  std::uint64_t z = state += 0x9E3779B97F4A7C15;
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EB;
  return z ^ (z >> 31);
}

std::uint32_t Random::below(std::uint32_t limit) {
  return static_cast<std::uint32_t>(((next() >> 32) * limit) >> 32);
}

Sim::Sim(std::uint64_t seed) : random(seed), ground(std::size_t{size} * size) {
  for (auto& tile : ground) tile = static_cast<std::uint8_t>(1 + random.below(4));
}

void Sim::tick() {
  switch (random.below(4)) {
  case 0: x = std::min(x + 1, size - 1); break;
  case 1: x = x > 0 ? x - 1 : 0; break;
  case 2: y = std::min(y + 1, size - 1); break;
  default: y = y > 0 ? y - 1 : 0; break;
  }
  auto& tile = ground[std::size_t{y} * size + x];
  if (tile > 0) --tile;
  ++ticks;
}

void Sim::place(std::uint32_t toX, std::uint32_t toY) {
  if (toX >= size || toY >= size) return;
  x = toX;
  y = toY;
}

std::uint64_t Sim::hash() const {
  // FNV-1a. A copy of the generator stands in for its state.
  std::uint64_t result = 0xCBF29CE484222325;
  const auto add = [&result](std::uint64_t value) {
    for (int i = 0; i < 8; ++i) {
      result = (result ^ (value & 0xFF)) * 0x100000001B3;
      value >>= 8;
    }
  };
  add(ticks);
  add(Random(random).next());
  add(x);
  add(y);
  for (const auto tile : ground) result = (result ^ tile) * 0x100000001B3;
  return result;
}

}
