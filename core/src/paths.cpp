#include "paths.hpp"

#include "random.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>

namespace core {

namespace {

constexpr std::int64_t furthest = 512; // tiles to the target, either way
constexpr std::int64_t around = 64;    // tiles past the start and the target that a way can go

/** Whether a number is between two others, or not far outside */
bool near(std::int64_t value, std::int64_t a, std::int64_t b) {
  return value >= std::min(a, b) - around && value <= std::max(a, b) + around;
}

}

bool tooFar(Point from, Point target) {
  return std::abs(std::int64_t{from.x} - target.x) > furthest ||
         std::abs(std::int64_t{from.y} - target.y) > furthest;
}

bool blocked(World& world, Point at) { return kind(world.front(at.x, at.y)).solid; }

bool climbs(World& world, Point at) { return kind(world.front(at.x, at.y)).climbs; }

bool stands(World& world, Point at, bool ladders) {
  const auto& under = kind(world.front(at.x, at.y + 1));
  return under.solid || (ladders && (under.climbs || climbs(world, at)));
}

bool grips(World& world, Point at) {
  return !blocked(world, at) && (blocked(world, {at.x - 1, at.y}) || blocked(world, {at.x + 1, at.y}));
}

std::optional<Point> inTheWay(World& world, Point from, Step step) {
  const Point above{from.x, from.y - 1};
  if (step.how == How::up && blocked(world, above)) return above; // room for their head
  if (blocked(world, step.at)) return step.at;
  return std::nullopt;
}

bool climbsOn(World& world, Point from, Step step) {
  if (step.how == How::scale) return grips(world, step.at);
  return step.how == How::up && grips(world, from) && blocked(world, {step.at.x, from.y}) &&
         !inTheWay(world, from, step);
}

bool follows(Point from, Step step) {
  const auto across = std::abs(std::int64_t{step.at.x} - from.x);
  const auto down = std::int64_t{step.at.y} - from.y;
  switch (step.how) {
  case How::walk:
  case How::drop:
  case How::bridge: return across == 1 && down == 0;
  case How::up: return across == 1 && down == -1;
  case How::fall: return across == 0 && down == 1;
  case How::rise:
  case How::scale:
  case How::ladder: return across == 0 && down == -1;
  case How::climb: return across == 0 && std::abs(down) == 1;
  }
  return false;
}

Moves moves(World& world, Point from, bool ladders) {
  const auto [x, y] = from;
  Moves found;
  if (!stands(world, from, ladders)) {
    found.add({{x, y + 1}, How::fall});
    return found;
  }
  for (const auto side : {x - 1, x + 1}) {
    if (!blocked(world, {side, y})) {
      found.add({{side, y}, How::walk});
    } else if (const Step up{{side, y - 1}, How::up}; !inTheWay(world, from, up)) {
      found.add(up);
    }
  }
  if (!ladders) return found;
  const Point above{x, y - 1}, under{x, y + 1};
  if (climbs(world, from) && !blocked(world, above)) found.add({above, How::climb});
  // They only stand over nothing solid by holding a ladder, or on top of one
  if (!blocked(world, under)) found.add({under, climbs(world, under) ? How::climb : How::fall});
  return found;
}

bool reaches(World& world, Point from, Point target) {
  const auto across = std::abs(std::int64_t{from.x} - target.x);
  const auto down = std::abs(std::int64_t{from.y} - target.y);
  if (across > 1 || down > 1) return false;
  return across + down < 2 || !blocked(world, {from.x, target.y}) || !blocked(world, {target.x, from.y});
}

std::size_t Search::slotOf(Point at) const {
  const auto both = std::uint64_t{static_cast<std::uint32_t>(at.y)} << 32 | static_cast<std::uint32_t>(at.x);
  auto slot = static_cast<std::size_t>(mix(both)) % slotCount;
  while (slots[slot] != 0 && seen[slots[slot] - 1].at != at) slot = (slot + 1) % slotCount;
  return slot;
}

void Search::visit(Point at, std::uint32_t before, How how) {
  const auto slot = slotOf(at);
  if (slots[slot] != 0) return;
  seen.push_back({at, before, how});
  slots[slot] = static_cast<std::uint32_t>(seen.size());
}

void Search::addBefore(std::vector<Step>& path, Step step) {
  const bool along = step.how == How::walk || step.how == How::bridge;
  if (along && !path.empty() && path.back().how == How::fall) step.how = How::drop;
  path.push_back(step);
}

void Search::clear() {
  // Last first, as looking for one goes past those that came before it
  for (; !seen.empty(); seen.pop_back()) slots[slotOf(seen.back().at)] = 0;
  costs.clear();
  spares.clear();
  queue.clear();
}

std::optional<std::vector<Step>> Search::find(World& world, Point from, Point target,
                                              const std::function<bool(Point)>& willDo, bool ladders,
                                              Closest* closest) {
  if (tooFar(from, target)) return std::nullopt;
  slots.resize(slotCount);
  const auto wayTo = [this](std::uint32_t place) {
    std::vector<Step> way;
    for (auto step = place; step != 0; step = seen[step].before)
      addBefore(way, {seen[step].at, seen[step].how});
    return way;
  };
  std::optional<std::vector<Step>> path;
  visit(from, 0, How::walk);
  for (std::uint32_t next = 0; next < seen.size() && next < most; ++next) { // it grows as it goes
    const auto here = seen[next].at;
    if (willDo(here)) {
      path = wayTo(next);
      break;
    }
    for (const auto& [to, how] : moves(world, here, ladders)) {
      if (near(to.x, from.x, target.x) && near(to.y, from.y, target.y)) visit(to, next, how);
    }
  }
  if (!path && closest != nullptr) {
    std::uint32_t best = 0;
    for (std::uint32_t place = 1; place < seen.size(); ++place) {
      const auto left = stepsLeft(seen[place].at, target);
      if (left >= closest->within || !stands(world, seen[place].at)) continue;
      closest->within = left;
      best = place;
    }
    closest->path = wayTo(best);
  }
  clear();
  return path;
}

}
