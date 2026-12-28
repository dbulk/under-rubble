#include "light.hpp"

#include <algorithm>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace core {

bool isLit(World& world, Point at) {
  std::vector<Point> torches;
  const auto first = World::placeOf(at.x - lightReach, at.y - lightReach);
  const auto last = World::placeOf(at.x + lightReach, at.y + lightReach);
  for (auto y = first.y; y <= last.y; ++y) {
    for (auto x = first.x; x <= last.x; ++x) {
      for (const auto& thing : world.chunk({x, y}).things) {
        if (thing.what == Tile::torch) torches.push_back({thing.x, thing.y});
      }
    }
  }
  constexpr auto side = std::size_t{2 * lightReach + 1};
  std::bitset<side * side> seen;
  struct Reached {
    Point at;
    std::int32_t away;
  };
  std::vector<Reached> found; // nearest first
  const auto reach = [&](Point to, std::int32_t away) {
    const std::int64_t across = std::int64_t{to.x} - at.x + lightReach;
    const std::int64_t down = std::int64_t{to.y} - at.y + lightReach;
    const auto place = static_cast<std::size_t>(down) * side + static_cast<std::size_t>(across);
    if (seen.test(place)) return;
    seen.set(place);
    if (!blocked(world, to)) found.push_back({to, away});
  };
  reach(at, 0);
  std::size_t next = 0;
  while (next < found.size()) { // which grows as it goes
    const auto [here, away] = found[next++];
    if (world.back(here.x, here.y) == Tile::air || std::ranges::contains(torches, here)) return true;
    if (away == lightReach) continue;
    for (const Point beside : {Point{here.x - 1, here.y}, Point{here.x + 1, here.y},
                               Point{here.x, here.y - 1}, Point{here.x, here.y + 1}})
      reach(beside, away + 1);
  }
  return false;
}

}
