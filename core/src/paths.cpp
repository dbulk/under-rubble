#include "paths.hpp"

#include "random.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <unordered_map>

namespace core {

namespace {

constexpr std::int64_t furthest = 512; // tiles to the target, either way
constexpr std::int64_t around = 64;    // tiles past the start and the target that a way can go
constexpr std::size_t most = 1 << 15;  // tiles to look at

struct Spread {
  std::size_t operator()(Point at) const {
    const auto both =
        std::uint64_t{static_cast<std::uint32_t>(at.y)} << 32 | static_cast<std::uint32_t>(at.x);
    return static_cast<std::size_t>(mix(both));
  }
};

bool solid(World& world, std::int32_t x, std::int32_t y) { return kind(world.front(x, y)).solid; }

/** Whether a number is between two others, or not far outside */
bool near(std::int64_t value, std::int64_t a, std::int64_t b) {
  return value >= std::min(a, b) - around && value <= std::max(a, b) + around;
}

}

bool stands(World& world, Point at) { return solid(world, at.x, at.y + 1); }

std::vector<Point> moves(World& world, Point from) {
  const auto [x, y] = from;
  if (!stands(world, from)) return {{x, y + 1}};
  std::vector<Point> found;
  for (const auto side : {x - 1, x + 1}) {
    if (!solid(world, side, y)) {
      found.push_back({side, y});
    } else if (!solid(world, x, y - 1) && !solid(world, side, y - 1)) {
      found.push_back({side, y - 1});
    }
  }
  return found;
}

bool reaches(World& world, Point from, Point target) {
  const auto across = std::abs(std::int64_t{from.x} - target.x);
  const auto down = std::abs(std::int64_t{from.y} - target.y);
  if (across > 1 || down > 1) return false;
  return across + down < 2 || !solid(world, from.x, target.y) || !solid(world, target.x, from.y);
}

std::optional<std::vector<Point>> findPath(World& world, Point from, Point target,
                                           const std::function<bool(Point)>& willDo) {
  if (std::abs(std::int64_t{from.x} - target.x) > furthest) return std::nullopt;
  if (std::abs(std::int64_t{from.y} - target.y) > furthest) return std::nullopt;
  std::unordered_map<Point, Point, Spread> before{{from, from}};
  std::vector<Point> queue{from};
  for (std::size_t next = 0; next < queue.size() && next < most; ++next) { // it grows as it goes
    const auto here = queue[next];
    if (willDo(here)) {
      std::vector<Point> path;
      for (auto step = here; step != from; step = before.at(step)) path.push_back(step);
      return path;
    }
    for (const auto to : moves(world, here)) {
      if (!near(to.x, from.x, target.x) || !near(to.y, from.y, target.y)) continue;
      if (before.emplace(to, here).second) queue.push_back(to);
    }
  }
  return std::nullopt;
}

}
