#include "paths.hpp"

#include "random.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>

namespace core {

namespace {

constexpr std::int64_t furthest = 512; // tiles to the target, either way
constexpr std::int64_t around = 64;    // tiles past the start and the target that a way can go
constexpr std::size_t most = 1 << 15;  // tiles to look at

// Each tile looked at adds two at most, so this is never more than half full
constexpr std::size_t slotCount = 4 * most;

bool solid(World& world, std::int32_t x, std::int32_t y) { return kind(world.front(x, y)).solid; }

/** Whether a number is between two others, or not far outside */
bool near(std::int64_t value, std::int64_t a, std::int64_t b) {
  return value >= std::min(a, b) - around && value <= std::max(a, b) + around;
}

}

bool stands(World& world, Point at) { return solid(world, at.x, at.y + 1); }

Moves moves(World& world, Point from) {
  const auto [x, y] = from;
  Moves found;
  if (!stands(world, from)) {
    found.add({x, y + 1});
    return found;
  }
  for (const auto side : {x - 1, x + 1}) {
    if (!solid(world, side, y)) {
      found.add({side, y});
    } else if (!solid(world, x, y - 1) && !solid(world, side, y - 1)) {
      found.add({side, y - 1});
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

std::size_t Search::slotOf(Point at) const {
  const auto both = std::uint64_t{static_cast<std::uint32_t>(at.y)} << 32 | static_cast<std::uint32_t>(at.x);
  auto slot = static_cast<std::size_t>(mix(both)) % slotCount;
  while (slots[slot] != 0 && seen[slots[slot] - 1].at != at) slot = (slot + 1) % slotCount;
  return slot;
}

void Search::visit(Point at, std::uint32_t before) {
  const auto slot = slotOf(at);
  if (slots[slot] != 0) return;
  seen.push_back({at, before});
  slots[slot] = static_cast<std::uint32_t>(seen.size());
}

void Search::clear() {
  // Last first, as looking for one goes past those that came before it
  for (; !seen.empty(); seen.pop_back()) slots[slotOf(seen.back().at)] = 0;
}

std::optional<std::vector<Point>> Search::find(World& world, Point from, Point target,
                                               const std::function<bool(Point)>& willDo) {
  if (std::abs(std::int64_t{from.x} - target.x) > furthest) return std::nullopt;
  if (std::abs(std::int64_t{from.y} - target.y) > furthest) return std::nullopt;
  slots.resize(slotCount);
  std::optional<std::vector<Point>> path;
  visit(from, 0);
  for (std::uint32_t next = 0; next < seen.size() && next < most; ++next) { // it grows as it goes
    const auto here = seen[next].at;
    if (willDo(here)) {
      path.emplace();
      for (auto step = next; step != 0; step = seen[step].before) path->push_back(seen[step].at);
      break;
    }
    for (const auto to : moves(world, here)) {
      if (near(to.x, from.x, target.x) && near(to.y, from.y, target.y)) visit(to, next);
    }
  }
  clear();
  return path;
}

}
