// Making a way towards something, a little way at a time. Nobody plans a whole route through rock: they look
// at what's near them, start on whatever seems best, and look again on the way. So it costs the same however
// far there is to go, and it doesn't matter much what others change meanwhile, or how hard the rock turns out
// to be. They do go into dead ends, and can dig themselves in.
//
// Going up can't turn around. A step up to the right and then one to the left would need a floor where
// they've just dug to make room for their head. So once they go along or up they keep on in that direction,
// until they next go down, or rise by placing a tile where they stand, which gives them a floor to turn on.
// Rising closes the way behind them, so they'd rather dig steps, which others can use too. With ladders they
// can go straight up and leave the way open.
//
// Where there's a wall beside them they can also climb it with nothing, but so slowly that it's for getting
// out of somewhere, or for where digging takes longer still. They go all the way up in one go.
//
// So with ladders it's worth mending a way that's there already, which is mostly broken where it crosses a
// cave or someone else's. Without any it isn't: they would fill one gap after another with tiles, and close
// the ways they mend.
#include "paths.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <iterator>
#include <tuple>

namespace core {

namespace {

constexpr std::uint32_t closing = 30;        // ticks they'd rather spend than close the way behind them
constexpr std::int32_t highest = -(1 << 28); // higher than anywhere to stand, so that Mode fits in y

/** Ticks it takes to come back later for what's put down somewhere, which they do for all that's above ground
 */
std::uint32_t takingBack(World& world, Point at) { return world.back(at.x, at.y) == Tile::air ? 24 : 0; }

Point under(Point at) { return {at.x, at.y + 1}; }
Point above(Point at) { return {at.x, at.y - 1}; }

/** Which ways they can go next. A tile can be come to in each, and they're searched as if they were separate
 * places, with the mode in the last bits of y. */
enum class Mode : std::uint8_t { either, left, right };
Point pack(Point at, Mode mode) { return {at.x, at.y * 4 + static_cast<std::int32_t>(mode)}; }
Point tileOf(Point packed) { return {packed.x, packed.y >> 2}; }
Mode modeOf(Point packed) { return static_cast<Mode>(packed.y & 3); }

/** Which of two places to look at later. The one with the least to go is first, and of those the first come
 * to, so that it's the same everywhere. */
constexpr auto later = [](const auto& a, const auto& b) {
  return std::tie(a.estimate, a.place) > std::tie(b.estimate, b.place);
};

// For mending a way
constexpr std::size_t mostMending = 1 << 12; // tiles to look at
constexpr std::uint32_t worthwhile = 20;     // ticks for each step left, or else they make a new way
constexpr std::uint32_t heading = 4;         // ticks a tile is taken to be. Over walking, it looks at less.
constexpr std::uint32_t bridging = 9;        // ticks, a little over what it takes, to save tiles
constexpr std::uint32_t risingBeside = 12;   // the same, where there's a way past
constexpr std::uint32_t risingClosed =
    200; // and where there isn't, so that they'd nearly always use a ladder

/** Whether there's a way down past a tile once it's filled, on either side */
bool leavesOpen(World& world, Point at) {
  return std::ranges::any_of(std::array{at.x - 1, at.x + 1}, [&](std::int32_t x) {
    return !blocked(world, {x, at.y}) && !blocked(world, {x, at.y - 1});
  });
}

}

std::uint32_t stepsLeft(Point from, Point target) {
  constexpr std::int64_t most = 1 << 20; // so that sums of ticks can't overflow
  const auto across = std::abs(std::int64_t{from.x} - target.x);
  const auto up = std::max(std::int64_t{from.y} - target.y, std::int64_t{0});
  const auto down = std::max(std::int64_t{target.y} - from.y, std::int64_t{0});
  return static_cast<std::uint32_t>(
      std::min(across + down + 2 * up + std::max(up - across, std::int64_t{0}), most));
}

std::optional<Point> closedCorner(World& world, Point from, Point target) {
  const Point corner{target.x, from.y};
  if (std::abs(target.x - from.x) != 1 || std::abs(target.y - from.y) != 1 || !blocked(world, corner) ||
      !blocked(world, {from.x, target.y}))
    return std::nullopt;
  return corner;
}

void Search::reach(Point at, How how, std::uint32_t before, std::uint32_t cost, Spare spare,
                   std::uint32_t left) {
  auto known = slots[slotOf(at)];
  if (known == 0) {
    visit(at, before, how);
    costs.push_back(cost);
    spares.push_back(spare);
    known = static_cast<std::uint32_t>(seen.size());
  } else if (cost < costs[known - 1]) {
    seen[known - 1].before = before;
    seen[known - 1].how = how;
    costs[known - 1] = cost;
    spares[known - 1] = spare;
  } else {
    return;
  }
  queue.push_back({cost + left, known - 1});
  std::ranges::push_heap(queue, later);
}

Search::Next Search::closest() {
  std::ranges::pop_heap(queue, later);
  const auto next = queue.back();
  queue.pop_back();
  return next;
}

void Search::scaleFrom(World& world, Point from, const std::function<void(Point, std::uint32_t)>& off) {
  auto takes = scaling;
  for (auto at = above(from); from.y - at.y <= furthestSight && grips(world, at); at = above(at)) {
    if (stands(world, at)) { // there's a ladder from here
      off(at, takes);
      return;
    }
    if (!blocked(world, above(at))) {
      for (const auto x : {at.x - 1, at.x + 1}) {
        if (blocked(world, {x, at.y}) && !blocked(world, {x, at.y - 1})) off({x, at.y - 1}, takes + walking);
      }
    }
    takes += scaling;
  }
}

std::vector<Step> Search::wayTo(std::uint32_t place) const {
  std::vector<Step> path;
  for (auto at = place; at != 0; at = seen[at].before) {
    const auto to = tileOf(seen[at].at);
    const auto last = tileOf(seen[seen[at].before].at);
    const auto how = seen[at].how;
    if (how == How::climb) { // which is never the start of a fall
      addBefore(path, {to, how});
      continue;
    }
    if (how == How::scale) {
      const bool aside = to.x != last.x;
      if (aside) addBefore(path, {to, How::up});
      for (auto y = aside ? to.y + 1 : to.y; y < last.y; ++y) addBefore(path, {{last.x, y}, How::scale});
      continue;
    }
    for (auto y = to.y; y > last.y; --y) addBefore(path, {{to.x, y}, How::fall});
    if (how != How::fall) addBefore(path, {{to.x, std::min(to.y, last.y)}, how});
  }
  return path;
}

std::optional<std::vector<Step>> Search::ahead(World& world, Point from, Point target, std::int32_t sight,
                                               const Means& means) {
  if (from.y < highest) return std::nullopt;
  slots.resize(slotCount);
  const auto distance = [from](Point at) {
    return std::max(std::abs(at.x - from.x), std::abs(at.y - from.y));
  };

  // What's out of sight is taken to be like what's in it, for whoever is digging
  std::uint32_t sum = 0, count = 0;
  for (auto y = from.y - sight; y <= from.y + sight; ++y) {
    for (auto x = from.x - sight; x <= from.x + sight; ++x, ++count) sum += means.digging({x, y});
  }
  const auto each = walking + sum / count;
  const auto left = [target, each](Point at) { return each * stepsLeft(at, target); };
  const auto reach = [&](Point packed, How how, std::uint32_t before, std::uint32_t cost, Spare spare) {
    this->reach(packed, how, before, cost, spare, left(tileOf(packed)));
  };

  reach(pack(from, Mode::either), How::walk, 0, 0, {.tiles = means.tiles, .ladders = means.ladders});
  std::uint32_t end = 0; // where to go, which is the closest place seen if there's nothing better
  bool arrives = false;
  while (!queue.empty()) {
    const auto [estimate, place] = closest();
    const auto here = tileOf(seen[place].at);
    const auto mode = modeOf(seen[place].at);
    if (estimate > costs[place] + left(here)) continue; // a quicker way here was found since

    if (stepsLeft(here, target) < stepsLeft(tileOf(seen[end].at), target)) end = place;
    arrives = means.willDo(here);
    const bool edge = distance(here) >= sight; // or past it, up a wall
    if (arrives || (edge && stepsLeft(here, target) < means.within)) {
      end = place;
      break;
    }
    if (edge) continue;

    /** Digs what's in the way of a step, which adds to what it costs and to what they have to place. False if
     * it can't be dug. */
    const auto open = [&](Step to, std::uint32_t& cost, Spare& spare) {
      const auto dig = [&](Point tile) {
        if (!blocked(world, tile)) return true;
        const auto takes = means.digging(tile);
        cost += takes;
        ++spare.tiles;
        return takes > 0;
      };
      return (to.how != How::up || dig(above(here))) && dig(to.at);
    };
    /** Takes a step, and falls as far as it goes */
    const auto step = [&](Step next, Mode after) {
      auto [to, how] = next;
      auto cost = costs[place] + (how == How::fall ? falling : walking);
      auto spare = spares[place];
      if (!open(next, cost, spare)) return;
      while (!(means.passing && to == target) && distance(to) <= sight && !stands(world, to)) {
        to = under(to);
        cost += falling;
      }
      if (distance(to) > sight) to = above(to); // they'll see the rest on the way down
      if (distance(to) <= sight)
        reach(pack(to, to.y > here.y ? Mode::either : after), how, place, cost, spare);
    };
    /** Takes a step that needs a tile placed first */
    const auto build = [&](Step to, Point tile, std::uint32_t takes, Mode after) {
      auto cost = costs[place] + placing + takes + takingBack(world, tile);
      auto spare = spares[place];
      if (!open(to, cost, spare)) return;
      auto& left = to.how == How::ladder ? spare.ladders : spare.tiles;
      if (left == 0 || !(to.how == How::ladder ? means.hangs : means.fills)(tile)) return;
      --left;
      reach(pack(to.at, after), to.how, place, cost, spare);
    };
    step({under(here), climbs(world, under(here)) ? How::climb : How::fall}, Mode::either);
    if (climbs(world, here)) {
      step({above(here), How::climb}, Mode::either);
    } else {
      build({above(here), How::ladder}, here, walking, Mode::either);
    }
    build({above(here), How::rise}, here, closing, Mode::either);
    scaleFrom(world, here, [&](Point to, std::uint32_t takes) {
      reach(pack(to, Mode::either), How::scale, place, costs[place] + takes, spares[place]);
    });
    for (const auto way : {Mode::left, Mode::right}) {
      if (mode != Mode::either && mode != way) continue;
      const Point side{way == Mode::left ? here.x - 1 : here.x + 1, here.y};
      step({side, How::walk}, way);
      if (!stands(world, side)) build({side, How::bridge}, under(side), walking, way);
      if (blocked(world, side)) step({above(side), How::up}, way);
    }
  }

  auto path = wayTo(end);
  clear();
  if (path.empty()) return std::nullopt;
  // They look again halfway, before what they can't see yet matters. Not once they've stopped trying ways
  // around, or they could go back and forth between two that look as good.
  if (!arrives && means.within == UINT32_MAX && path.size() > 4) {
    auto rest = path.begin() + static_cast<std::ptrdiff_t>(path.size() / 2);
    // nor stop in mid-air
    while (rest != path.begin() && (std::prev(rest)->how == How::fall || rest->how == How::scale)) --rest;
    path.erase(path.begin(), rest);
  }
  return path;
}

std::optional<std::vector<Step>> Search::mend(World& world, Point from, Point target, const Means& means) {
  if (from.y < highest || tooFar(from, target)) return std::nullopt;
  slots.resize(slotCount);
  const auto limit = worthwhile * stepsLeft(from, target);
  const auto reach = [&](Point at, How how, std::uint32_t before, std::uint32_t cost, Spare spare) {
    const auto left =
        heading * static_cast<std::uint32_t>(std::max({std::abs(at.x - target.x), at.y - target.y, 0}));
    if (cost + left <= limit) this->reach(pack(at, Mode::either), how, before, cost, spare, left);
  };

  reach(from, How::walk, 0, 0, {.tiles = means.tiles, .ladders = means.ladders});
  std::uint32_t end = 0;
  while (!queue.empty() && seen.size() < mostMending) {
    const auto place = closest().place;
    const auto here = tileOf(seen[place].at);
    if (means.willDo(here)) {
      end = place;
      break;
    }
    const auto cost = costs[place];
    const auto spare = spares[place];
    /** Takes a step, and falls as far as it goes */
    const auto step = [&](Point to, How how) {
      auto takes = cost + (how == How::fall ? falling : walking);
      for (; to != target && !stands(world, to) && takes < limit; takes += falling) to = under(to);
      reach(to, how, place, takes, spare);
    };
    if (!blocked(world, under(here))) step(under(here), climbs(world, under(here)) ? How::climb : How::fall);
    const bool headroom = !blocked(world, above(here));
    if (headroom && climbs(world, here)) {
      step(above(here), How::climb);
    } else if (headroom && spare.ladders > 0 && means.hangs(here)) {
      reach(above(here), How::ladder, place, cost + placing + walking + takingBack(world, here),
            {.tiles = spare.tiles, .ladders = spare.ladders - 1});
    }
    if (headroom && spare.tiles > 0 && means.fills(here)) {
      reach(above(here), How::rise, place,
            cost + (leavesOpen(world, here) ? risingBeside : risingClosed) + takingBack(world, here),
            {.tiles = spare.tiles - 1, .ladders = spare.ladders});
    }
    if (means.scales) {
      scaleFrom(world, here,
                [&](Point to, std::uint32_t takes) { reach(to, How::scale, place, cost + takes, spare); });
    }
    for (const auto x : {here.x - 1, here.x + 1}) {
      const Point side{x, here.y};
      if (blocked(world, side)) {
        if (headroom && !blocked(world, above(side))) step(above(side), How::up);
        continue;
      }
      step(side, How::walk);
      if (!stands(world, side) && spare.tiles > 0 && means.fills(under(side)))
        reach(side, How::bridge, place, cost + bridging + takingBack(world, under(side)),
              {.tiles = spare.tiles - 1, .ladders = spare.ladders});
    }
  }
  auto path = wayTo(end);
  clear();
  if (path.empty()) return std::nullopt;
  return path;
}

}
