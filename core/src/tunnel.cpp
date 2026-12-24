// Digging towards something, a little way at a time. Nobody plans a whole route through rock: they look at
// what's near them, start on whatever seems best, and look again on the way. So it costs the same however far
// there is to go, and it doesn't matter much what others change meanwhile, or how hard the rock turns out to
// be. They do go into dead ends, and can dig themselves in.
//
// Going up can't turn around. A step up to the right and then one to the left would need a floor where
// they've just dug to make room for their head. So once they go along or up they keep on in that direction,
// until they next go down.
#include "paths.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <tuple>

namespace core {

namespace {

constexpr std::int32_t highest = -(1 << 28); // higher than anywhere to stand, so that Mode fits in y

bool solid(World& world, Point at) { return kind(world.front(at.x, at.y)).solid; }
Point under(Point at) { return {at.x, at.y + 1}; }

/** Which ways they can go next. A tile can be come to in each, and they're searched as if they were separate
 * places, with the mode in the last bits of y. */
enum class Mode : std::uint8_t { either, left, right };
Point pack(Point at, Mode mode) { return {at.x, at.y * 4 + static_cast<std::int32_t>(mode)}; }
Point tileOf(Point packed) { return {packed.x, packed.y >> 2}; }
Mode modeOf(Point packed) { return static_cast<Mode>(packed.y & 3); }

}

std::uint32_t stepsLeft(Point from, Point target) {
  constexpr std::int64_t most = 1 << 20; // so that sums of ticks can't overflow
  const auto across = std::abs(std::int64_t{from.x} - target.x);
  const auto up = std::max(std::int64_t{from.y} - target.y, std::int64_t{0});
  const auto down = std::max(std::int64_t{target.y} - from.y, std::int64_t{0});
  return static_cast<std::uint32_t>(
      std::min(across + down + 2 * up + 8 * std::max(up - across, std::int64_t{0}), most));
}

std::optional<Point> closedCorner(World& world, Point from, Point target) {
  const Point corner{target.x, from.y};
  if (std::abs(target.x - from.x) != 1 || std::abs(target.y - from.y) != 1 || !solid(world, corner) ||
      !solid(world, {from.x, target.y}))
    return std::nullopt;
  return corner;
}

std::optional<Point> inTheWay(World& world, Point from, Point to) {
  const Point above{from.x, from.y - 1};
  if (to.y < from.y && solid(world, above)) return above;
  if (solid(world, to)) return to;
  return std::nullopt;
}

std::optional<std::vector<Point>> Search::ahead(World& world, Point from, Point target, std::int32_t sight,
                                                const std::function<std::uint32_t(Tile)>& digging) {
  if (from.y < highest) return std::nullopt;
  slots.resize(slotCount);
  const auto distance = [from](Point at) {
    return std::max(std::abs(at.x - from.x), std::abs(at.y - from.y));
  };

  // What's out of sight is taken to be like what's in it, for whoever is digging
  std::uint32_t sum = 0, count = 0;
  for (auto y = from.y - sight; y <= from.y + sight; ++y) {
    for (auto x = from.x - sight; x <= from.x + sight; ++x, ++count) sum += digging(world.front(x, y));
  }
  const auto each = walking + sum / count;
  const auto left = [target, each](Point at) { return each * stepsLeft(at, target); };
  // The least first, and of those the first come to, so that it's the same everywhere
  const auto later = [](const Next& a, const Next& b) {
    return std::tie(a.estimate, a.place) > std::tie(b.estimate, b.place);
  };
  /** Takes note of a way to somewhere, if it's the quickest so far */
  const auto reach = [&](Point packed, std::uint32_t before, std::uint32_t cost) {
    auto known = slots[slotOf(packed)];
    if (known == 0) {
      visit(packed, before);
      costs.push_back(cost);
      known = static_cast<std::uint32_t>(seen.size());
    } else if (cost < costs[known - 1]) {
      seen[known - 1].before = before;
      costs[known - 1] = cost;
    } else {
      return;
    }
    queue.push_back({cost + left(tileOf(packed)), known - 1});
    std::ranges::push_heap(queue, later);
  };

  reach(pack(from, Mode::either), 0, 0);
  std::uint32_t end = 0; // where to go, which is the closest place seen if there's nothing better
  bool arrives = false;
  while (!queue.empty()) {
    std::ranges::pop_heap(queue, later);
    const auto [estimate, place] = queue.back();
    queue.pop_back();
    const auto here = tileOf(seen[place].at);
    const auto mode = modeOf(seen[place].at);
    if (estimate > costs[place] + left(here)) continue; // a quicker way here was found since

    if (stepsLeft(here, target) < stepsLeft(tileOf(seen[end].at), target)) end = place;
    const auto corner = closedCorner(world, here, target);
    const bool opens = corner && digging(world.front(corner->x, corner->y)) > 0;
    arrives = here == target || opens || reaches(world, here, target);
    if (arrives || distance(here) == sight) {
      end = place;
      break;
    }

    /** Digs what's in the way of a step, takes it, and falls as far as it goes */
    const auto step = [&](Point to, Mode next) {
      auto cost = costs[place] + (to.x == here.x ? 0 : walking);
      for (const auto tile : {Point{here.x, here.y - 1}, to}) {
        if ((tile != to && to.y >= here.y) || !solid(world, tile)) continue;
        const auto takes = digging(world.front(tile.x, tile.y));
        if (takes == 0) return;
        cost += takes;
      }
      if (to.y > here.y) cost += falling;
      while (distance(to) <= sight && !solid(world, under(to))) {
        to = under(to);
        cost += falling;
      }
      if (distance(to) > sight) to = {to.x, to.y - 1}; // they'll see the rest on the way down
      if (distance(to) <= sight) reach(pack(to, to.y > here.y ? Mode::either : next), place, cost);
    };
    step(under(here), Mode::either);
    for (const auto way : {Mode::left, Mode::right}) {
      if (mode != Mode::either && mode != way) continue;
      const auto side = way == Mode::left ? here.x - 1 : here.x + 1;
      step({side, here.y}, way);
      if (solid(world, {side, here.y})) step({side, here.y - 1}, way);
    }
  }

  std::vector<Point> path;
  for (auto at = end; at != 0; at = seen[at].before) {
    const auto to = tileOf(seen[at].at);
    const auto last = tileOf(seen[seen[at].before].at);
    // Along and then down, or just down
    for (auto y = to.y; y > last.y; --y) path.push_back({to.x, y});
    if (to.x != last.x) path.push_back({to.x, std::min(to.y, last.y)});
  }
  clear();
  costs.clear();
  queue.clear();
  if (path.empty()) return std::nullopt;
  // They look again halfway, before what they can't see yet matters
  if (!arrives && path.size() > 4)
    path.erase(path.begin(), path.begin() + static_cast<std::ptrdiff_t>(path.size() / 2));
  return path;
}

}
