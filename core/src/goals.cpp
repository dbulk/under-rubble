// Goals: jobs that say how the world should be, and not what to do. What each one wants is a list in
// goals.hpp. Whenever someone comes to one, it looks at the world and puts the next step towards it in front,
// which is a job like any other, and can be another goal. So nothing keeps a plan. Several can work on the
// same one, and it copes with whatever changes.
#include "goals.hpp"

#include "crops.hpp"
#include "trees.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <expected>
#include <iterator>
#include <ranges>
#include <set>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

namespace core {

namespace {

constexpr std::int32_t surroundings = 6;  // tiles past the inside, to look for ladders to take down again
constexpr std::uint32_t mostTidying = 30; // steps to take back ladders, once a goal is done
constexpr std::int32_t deepestFill = 16;  // rows under level ground that are filled up
constexpr std::size_t mostLitter = 20;    // tiles that someone remembers they put down
constexpr std::size_t largestRoom = std::size_t{longestSide} * longestSide; // or it's just part of a cave

/** Whether a tile is in the ring around what a build job makes, which is its floor, walls and roof */
bool around(const Job& job, Point at) {
  // A mine and a field have only the floor, and so does ground to level
  if (job.kind == Job::Kind::shaft) return false;
  if (job.isWay() || job.isField() || job.isSite())
    return at.x >= job.corner.x && at.x < job.corner.x + job.size.wide && at.y == job.footIn(at.x) + 1;
  const auto [left, top] = job.corner;
  const auto [wide, tall] = job.size;
  const bool outside = at.x < left || at.x >= left + wide || at.y < top || at.y >= top + tall;
  return outside && at.x >= left - 1 && at.x <= left + wide && at.y >= top - 1 && at.y <= top + tall;
}

/** Everything around it but the doorway, in the order to place them: the floor, then the walls from the
 * bottom up, then the roof from its ends inwards, so that each has something to hold on to */
std::vector<Point> shellOf(const Job& job) {
  const auto [left, top] = job.corner;
  const auto [wide, tall] = job.size;
  const auto right = left + wide - 1, bottom = top + tall - 1;
  std::vector<Point> shell;
  for (auto x = left - 1; x <= right + 1; ++x) shell.push_back({x, bottom + 1});
  for (auto y = bottom; y >= top; --y) {
    for (const auto x : {left - 1, right + 1}) {
      if (!job.doorway({x, y})) shell.push_back({x, y});
    }
  }
  for (auto in = 0; in <= (wide + 1) / 2; ++in) {
    shell.push_back({left - 1 + in, top - 1});
    if (left - 1 + in != right + 1 - in) shell.push_back({right + 1 - in, top - 1});
  }
  return shell;
}

}

bool Job::doorway(Point tile) const {
  return std::ranges::any_of(openings, [tile](const Opening& each) {
    return each.what == Tile::door && tile.x == each.at.x && tile.y <= each.at.y &&
           tile.y > each.at.y - core::kind(Tile::door).tall;
  });
}

bool Job::hatchway(Point tile) const {
  return std::ranges::contains(openings, Opening{.what = Tile::hatch, .at = tile});
}

std::int32_t Job::footIn(std::int32_t x) const {
  const auto low = corner.y + size.tall - 1;
  if (kind != Kind::steps) return low;
  // It begins on one side, a step down from the opening or a step up from it
  const auto [across, row] = openings.front().at;
  const auto in = across < corner.x ? x - corner.x : corner.x + size.wide - 1 - x;
  return row < low - size.wide + 1 ? row + 1 + in : row - 1 - in;
}

bool Job::covers(Point tile) const {
  const bool inside = tile.x >= corner.x && tile.x < corner.x + size.wide && tile.y >= corner.y &&
                      tile.y < corner.y + size.tall;
  if (isWay() && kind != Kind::shaft)
    return (inside && tile.y <= footIn(tile.x) && tile.y > footIn(tile.x) - headroom) || around(*this, tile);
  return isGoal() && (inside || around(*this, tile));
}

bool Job::keeps(Point tile) const { return isGoal() && around(*this, tile) && !doorway(tile); }

bool Job::clashes(const Job& other) const {
  if (isField() || other.isField()) {
    const auto& field = isField() ? *this : other;
    const auto& each = isField() ? other : *this;
    if (each.isSame(field)) return false;
    // They may be side by side, but nothing goes over a field or in its earth
    const auto walls = each.isRoom() ? 1 : 0;
    return each.corner.x - walls < field.corner.x + field.size.wide &&
           field.corner.x < each.corner.x + each.size.wide + walls &&
           each.corner.y - walls <= field.corner.y + field.size.tall;
  }
  if (isWay() && other.isWay()) {
    // They may meet and cross anywhere but where one would take away the other's floor. A ladder can be stood
    // on as well as a floor can.
    if (kind == Kind::shaft || other.kind == Kind::shaft) return false;
    const auto undercuts = [](const Job& one, const Job& floor) {
      const auto first = std::max(one.corner.x, floor.corner.x);
      const auto last = std::min(one.corner.x + one.size.wide, floor.corner.x + floor.size.wide);
      for (auto x = first; x < last; ++x) {
        const Point under{x, floor.footIn(x) + 1};
        if (one.covers(under) && !one.keeps(under)) return true;
      }
      return false;
    };
    return undercuts(*this, other) || undercuts(other, *this);
  }
  if (corner == other.corner && size == other.size) return openings != other.openings;
  const bool within = corner.x <= other.corner.x + other.size.wide &&
                      other.corner.x <= corner.x + size.wide &&
                      corner.y <= other.corner.y + other.size.tall && other.corner.y <= corner.y + size.tall;
  // Two may share a wall, but not one with an opening in it that only one of them has
  const auto shuts = [](const Job& one, const Job& open) {
    return std::ranges::any_of(open.openings, [&one](const Opening& each) {
      const auto tall = isThing(each.what) ? core::kind(each.what).tall : 1;
      for (auto up = 0; up < tall; ++up) {
        const Point tile{each.at.x, each.at.y - up};
        if (one.keeps(tile) && !one.hatchway(tile)) return true;
      }
      return false;
    });
  };
  return within || shuts(*this, other) || shuts(other, *this);
}

bool Sim::isDoor(Point at) {
  const auto* thing = world.thingAt(at.x, at.y);
  return thing != nullptr && thing->what == Tile::door && Point{thing->x, thing->y} == at;
}

bool Sim::hasDoors(const Job& goal) {
  return std::ranges::all_of(
      goal.openings, [this](const Opening& each) { return each.what != Tile::door || isDoor(each.at); });
}

const Shared* Sim::partBefore(const Job& part) const {
  if (part.isWay()) {
    const auto from = part.openings.front().at;
    for (const auto which : goalsAt(from)) {
      const auto& goal = shared[which].goal;
      if (goal.isWay() && !goal.isSame(part) && goal.covers(from) && !goal.keeps(from)) return &shared[which];
    }
    return nullptr;
  }
  for (const auto& way : part.openings) {
    if (way.what == Tile::door || way.at.y < part.corner.y) continue; // it's in a side or the roof
    for (const auto which : goalsAt(way.at)) {
      const auto& goal = shared[which].goal;
      if (goal.corner.y > way.at.y && std::ranges::contains(goal.openings, way)) return &shared[which];
    }
  }
  return nullptr;
}

Point Sim::wayIn(const Job& goal) const {
  if (goal.isField() || goal.isSite()) return goal.corner;
  if (goal.isWay()) return goal.openings.front().at;
  const auto* part = &goal;
  while (const auto* below = partBefore(*part)) part = &below->goal; // which ends, as each is further down
  const auto door = std::ranges::find(part->openings, Tile::door, &Opening::what);
  if (door != part->openings.end()) return door->at;
  return std::ranges::max(part->openings, {}, [](const Opening& each) { return each.at.y; }).at;
}

std::optional<Room> Sim::roomAt(Point at) {
  const auto isDoor = [this](Point where) {
    const auto* thing = world.thingAt(where.x, where.y);
    return thing != nullptr && thing->what == Tile::door;
  };
  const auto isHatch = [this](Point where) { return world.front(where.x, where.y) == Tile::hatch; };
  if (blocked(world, at) || isDoor(at) || isHatch(at)) return std::nullopt;
  Room room;
  std::vector<Point> doors, hatches;
  std::set<std::pair<std::int32_t, std::int32_t>> seen{{at.x, at.y}};
  room.tiles.push_back(at);
  for (std::size_t next = 0; next < room.tiles.size(); ++next) { // it grows as it goes
    const auto [x, y] = room.tiles[next];
    if (room.tiles.size() > largestRoom || world.back(x, y) == Tile::air) return std::nullopt;
    if (const auto* thing = world.thingAt(x, y);
        thing != nullptr && Point{thing->x, thing->y} == Point{x, y}) {
      room.beds += thing->what == Tile::bed ? 1 : 0;
      room.torches += thing->what == Tile::torch ? 1 : 0;
    }
    for (const Point side : {Point{x, y - 1}, Point{x - 1, y}, Point{x + 1, y}, Point{x, y + 1}}) {
      if (blocked(world, side)) continue;
      if (isDoor(side)) {
        const auto* door = world.thingAt(side.x, side.y);
        const Point foot{door->x, door->y};
        if (!std::ranges::contains(doors, foot)) doors.push_back(foot);
      } else if (isHatch(side)) {
        if (!std::ranges::contains(hatches, side)) hatches.push_back(side);
      } else if (seen.emplace(side.x, side.y).second) {
        room.tiles.push_back(side);
      }
    }
  }
  if (doors.empty() && hatches.empty()) return std::nullopt;
  room.doors = static_cast<std::uint32_t>(doors.size());
  room.hatches = static_cast<std::uint32_t>(hatches.size());
  return room;
}

std::expected<Job, Tile> Sim::obtain(const Person& person, Tile what, bool waits) {
  const auto step = [](Job job) {
    job.part = Job::Part::step;
    return job;
  };
  const auto& bag = person.carried;
  const auto* recipe = recipeFor(what);
  if (recipe != nullptr && bag.canMake(*recipe))
    return step({.kind = Job::Kind::make, .at = person.at, .material = what});
  const Job unload{.kind = Job::Kind::unload, .at = home};
  // Out of sight of the chest they find their own, but for what only miners bring
  const bool near = std::abs(person.at.x - home.x) <= lookAround || core::kind(what).rock;
  if (near && hoard.count(what) > 0)
    return step(bag.hasRoom(what) ? Job{.kind = Job::Kind::fetch, .at = home, .material = what} : unload);
  if (recipe != nullptr) {
    std::optional<Job> first;
    for (const auto& part : recipe->from) {
      if (bag.count(part.what) >= part.needs) continue;
      const auto job = obtain(person, part.what, waits);
      if (!job) return job; // so there's no use in getting the rest
      if (!first) first = *job;
      // They leave the rest for others who may be waiting for it
      if (first->kind == Job::Kind::fetch && first->material == part.what && core::kind(part.what).rock)
        first->left = part.needs - bag.count(part.what);
    }
    return first ? *first : step(unload); // as all that's missing is room for it
  }
  if (what != Tile::trunk && !inGround(what)) return std::unexpected(what);
  if (core::kind(what).rock && !waits) return std::unexpected(what); // as there's none in the chest
  if (!bag.hasRoom(what)) return step(unload);
  if (core::kind(what).rock) return step({.kind = Job::Kind::fetch, .at = home, .material = what});
  if (what == Tile::earth)
    return step({.kind = Job::Kind::gather, .at = home, .material = what, .left = mostInSlot});
  // What someone else left, or a tree, or else the chest however far, before they go looking
  const auto number = static_cast<std::uint32_t>(&person - people.data()) + 1;
  const auto needed = std::min(mostInSlot, mostInSlot + 1 - std::min(bag.count(what), mostInSlot));
  if (const auto lies = nearestLying(person.at, person.sight, what, number))
    return step({.kind = Job::Kind::pick, .at = *lies, .material = what, .left = needed});
  if (hoard.count(what) > 0 && !nearestTree(person.at))
    return step({.kind = Job::Kind::fetch, .at = home, .material = what});
  const auto tree = towardsTrees(person.at);
  if (!tree) return std::unexpected(what);
  return step({.kind = Job::Kind::gather, .at = *tree});
}

std::optional<Point> Sim::nearestWild(Point from, std::int32_t within) {
  for (std::int32_t away = 0; away <= within; ++away) {
    for (const auto x : {from.x - away, from.x + away}) {
      if (!World::holds(World::placeOf(x, from.y))) continue;
      const auto foot = footIn(x);
      if (world.front(x, foot.y) != Tile::grain || world.changedBy(x, foot.y) != 0) continue;
      if (std::ranges::none_of(goalsAt(foot), [&](auto which) { return shared[which].goal.covers(foot); }))
        return foot;
    }
  }
  return std::nullopt;
}

std::optional<Job> Sim::seedFor(const Person& person, std::uint32_t needed, bool far) {
  const auto has = person.carried.count(Tile::grain);
  if (has >= needed) return std::nullopt;
  const auto inChest = hoard.count(Tile::grain) > 0;
  const Job unload{.kind = Job::Kind::unload, .at = home};
  Job fetch{.kind = Job::Kind::fetch, .at = home, .material = Tile::grain, .left = needed - has};
  if (!person.carried.hasRoom(Tile::grain)) return has > 0 ? std::nullopt : std::optional(unload);
  if (inChest && (has == 0 || reaches(world, person.at, home))) return fetch;
  const auto number = static_cast<std::uint32_t>(&person - people.data()) + 1;
  far &= has == 0;
  if (const auto lies = nearestLying(person.at, far ? seesGrain : samePatch, Tile::grain, number))
    return Job{.kind = Job::Kind::pick, .at = *lies, .material = Tile::grain, .left = needed - has};
  if (const auto wild = nearestWild(person.at, far ? farthestTree : samePatch))
    return Job{.kind = Job::Kind::dig, .at = *wild};
  if (!far) return std::nullopt;
  if (const auto further = furtherOut(person.at)) return Job{.kind = Job::Kind::walk, .at = *further};
  return std::nullopt;
}

std::optional<Sim::Near> Sim::nearest(const Person& person, std::span<const Job> jobs,
                                      std::optional<Point> awayFrom) {
  std::optional<Near> found;
  if (jobs.empty()) return found;
  const auto away = [&](const Job& job) {
    return std::abs(job.at.x - awayFrom->x) + std::abs(job.at.y - awayFrom->y);
  };
  // Most of the tiles it looks at are near none of them
  const auto [left, right] =
      std::ranges::minmax(jobs | std::views::transform([](const Job& job) { return job.at.x; }));
  const auto [top, bottom] =
      std::ranges::minmax(jobs | std::views::transform([](const Job& job) { return job.at.y; }));
  search.find(world, person.at, jobs.front().at, [&](Point from) {
    if (from.x < left - 1 || from.x > right + 1 || from.y < top - 1 || from.y > bottom + 1) return false;
    for (const auto& job : jobs) {
      if (!placesFrom(world, from, job.at, job.kind == Job::Kind::place ? job.material : Tile::air)) continue;
      if (found && away(job) <= away(found->job)) continue;
      found = Near{.job = job, .from = from};
      if (!awayFrom) return true;
    }
    return false;
  });
  return found;
}

Sim::Next Sim::stepTo(const Person& person, const Near& near) {
  auto job = near.job;
  // To dig, they'd go straight there, through whatever is in between
  if (job.kind == Job::Kind::dig && !reaches(world, person.at, job.at))
    job = {.kind = Job::Kind::walk, .at = near.from};
  job.part = Job::Part::step;
  return {.what = Next::What::step, .step = job};
}

std::vector<Job> Sim::claims(const Job& goal, std::uint32_t by) const {
  std::vector<Job> found;
  const auto first = World::placeOf(goal.corner.x - 1, goal.corner.y - 1);
  const auto last = World::placeOf(goal.corner.x + goal.size.wide, goal.corner.y + goal.size.tall);
  for (auto y = first.y; y <= last.y; ++y) {
    for (auto x = first.x; x <= last.x; ++x) {
      for (const auto number : presence.in({x, y}).people) {
        const auto& jobs = people[number - 1].jobs;
        if (number == by || jobs.empty() || jobs.front().part != Job::Part::step) continue;
        // One that's a goal is only waiting
        if (!jobs.front().isGoal() && goal.covers(jobs.front().at)) found.push_back(jobs.front());
      }
    }
  }
  return found;
}

bool Sim::stays(Point at) {
  const auto [x, y] = at;
  if (std::ranges::any_of(goalsAt(at), [&](auto which) {
        const auto& goal = shared[which].goal;
        return goal.kind == Job::Kind::shaft && goal.covers(at);
      }))
    return true;
  auto top = y;
  while (world.front(x, top) == Tile::ladder) --top;
  return top < y && world.front(x, top) == Tile::hatch;
}

std::vector<Point> Sim::strayLadders(const Job& goal, std::uint32_t by) {
  std::vector<Point> found;
  for (auto x = goal.corner.x - surroundings; x < goal.corner.x + goal.size.wide + surroundings; ++x) {
    for (auto y = goal.corner.y - surroundings; y < goal.corner.y + goal.size.tall + surroundings; ++y) {
      if (world.front(x, y) == Tile::ladder && world.changedBy(x, y) == by && !stays({x, y}))
        found.push_back({x, y});
    }
  }
  if (found.empty()) return found;
  const auto out = [&](bool ladders) {
    return search.find(world, wayIn(goal), home, [&](Point at) { return reaches(world, at, home); }, ladders);
  };
  if (out(false)) return found;
  const auto way = out(true);
  if (!way) return found; // so they're no use for that
  const auto needed = [&](Point at) {
    auto foot = at.y, top = at.y;
    while (climbs(world, {at.x, foot + 1})) ++foot;
    while (climbs(world, {at.x, top - 1})) --top;
    return std::ranges::any_of(*way, [&](const Step& step) { // on it, or on top of it
      return step.at.x == at.x && step.at.y >= top - 1 && step.at.y <= foot;
    });
  };
  std::erase_if(found, needed);
  return found;
}

void Sim::addLack(const Job& goal, const Want& want, Lack& lack) {
  using Kind = Job::Kind;
  using What = Want::What;
  const auto [left, top] = goal.corner;
  const auto right = left + goal.size.wide - 1, bottom = top + goal.size.tall - 1;
  const auto add = [&](const Job& job) {
    lack.jobs.push_back(job);
    ++lack.count;
  };
  const auto eachInside = [&](const auto& see) {
    for (auto y = top; y <= bottom; ++y) {
      for (auto x = left; x <= right; ++x) see(Point{x, y});
    }
  };
  // Digs whatever is where something has to go, or else puts it there
  const auto put = [&](Point at, Tile what) {
    const bool full = !empty(world.front(at.x, at.y)) || world.thingAt(at.x, at.y) != nullptr;
    return full ? Job{.kind = Kind::dig, .at = at} : Job{.kind = Kind::place, .at = at, .material = what};
  };
  const auto inTheWay = [&](Point at) {
    const auto there = world.front(at.x, at.y);
    return !empty(there) && there != Tile::ladder;
  };

  // Every ladder inside that isn't meant to stay, from the top. One with another over it waits, as that may
  // be on its way up to the other.
  const auto takeDown = [&](const auto& found) {
    eachInside([&](Point at) {
      if (world.front(at.x, at.y) != Tile::ladder || stays(at)) return;
      auto over = at.y;
      while (over >= top && climbs(world, {at.x, over})) --over;
      while (over >= top && !climbs(world, {at.x, over})) --over;
      found(Job{.kind = Kind::dig, .at = at}, over < top);
    });
  };

  switch (want.what) {
  case What::closed: {
    // A corner that's closed off already can't be reached, and nothing gets in by it
    const auto closedOff = [&](Point at) {
      const Point beside{std::clamp(at.x, left, right), at.y}, over{at.x, std::clamp(at.y, top, bottom)};
      return beside.x != at.x && over.y != at.y && blocked(world, beside) && blocked(world, over);
    };
    for (const auto at : shellOf(goal)) {
      if (goal.hatchway(at)) {
        if (world.front(at.x, at.y) != Tile::hatch) add(put(at, Tile::hatch));
      } else if (!blocked(world, at) && !closedOff(at))
        add(put(at, goal.material));
    }
    break;
  }
  case What::doored:
    for (const auto& [what, foot] : goal.openings) {
      if (what != Tile::door || isDoor(foot)) continue;
      const auto lower = put(foot, Tile::door), upper = put({foot.x, foot.y - 1}, Tile::door);
      add(lower.kind == Kind::place && upper.kind == Kind::dig ? upper : lower);
    }
    break;
  case What::open:
    eachInside([&](Point at) {
      if (inTheWay(at) && digsIn(at) > 0) add({.kind = Kind::dig, .at = at});
    });
    break;
  case What::backed:
    eachInside([&](Point at) {
      if (world.back(at.x, at.y) != Tile::air) return;
      if (inTheWay(at)) {
        ++lack.count; // for when that's gone
      } else {
        add({.kind = Kind::wall, .at = at, .material = goal.material});
      }
    });
    break;
  case What::laddered:
    for (const auto& [what, wayUp] : goal.openings) {
      if (what != Tile::hatch || wayUp.y > top) continue;
      for (Point at{wayUp.x, bottom}; at.y >= top; --at.y) {
        if (world.front(at.x, at.y) != Tile::ladder) add(put(at, Tile::ladder));
      }
    }
    break;
  case What::sunk:
    for (auto y = top; y <= bottom; ++y) {
      const Point rung{left, y};
      if (world.front(left, y) == Tile::ladder) continue;
      ++lack.count;
      if (lack.count == 1) lack.jobs.push_back(put(rung, Tile::ladder));
    }
    break;
  case What::stepped:
    for (auto x = left; x <= right; ++x) {
      const auto foot = goal.footIn(x);
      for (auto y = foot; y >= top && y > foot - headroom; --y) {
        if (blocked(world, {x, y})) add({.kind = Kind::dig, .at = {x, y}});
      }
      // A shaft may go on down from here, and its ladder is the floor there once it's up. Filling the hole
      // until then would only undo it.
      if (const Point under{x, foot + 1}; !blocked(world, under) && !climbs(world, under) && !stays(under))
        add(put(under, goal.material));
    }
    break;
  case What::bare:
    takeDown([&](const Job& job, bool first) {
      ++lack.count;
      if (first) lack.jobs.push_back(job);
    });
    break;
  case What::has: {
    // Any spot will do, from the top, so that a torch goes up on the wall
    bool there = false;
    std::vector<Job> spots;
    eachInside([&](Point at) {
      const auto* thing = world.thingAt(at.x, at.y);
      there |= thing != nullptr && thing->what == want.thing;
      if (at.x + core::kind(want.thing).wide - 1 <= right && hasSpot(want.thing, at))
        spots.push_back({.kind = Kind::place, .at = at, .material = want.thing});
    });
    if (there) break;
    // A room can be done with ladders left in it, and in a small one they may be all that's in the way
    if (spots.empty()) {
      takeDown([&](const Job& job, bool first) {
        if (first) spots.push_back(job);
      });
    }
    lack.jobs.insert(lack.jobs.end(), spots.begin(), spots.end());
    ++lack.count;
    break;
  }
  case What::goal: {
    const Job inner{.kind = want.goal,
                    .at = goal.corner,
                    .material = goal.material,
                    .corner = goal.corner,
                    .size = goal.size,
                    .openings = goal.openings};
    if (!achieved(inner)) add(inner);
    break;
  }
  case What::tilled:
    for (auto x = left; x <= right; ++x) {
      const Point at{x, bottom}, under{x, bottom + 1};
      const auto there = world.front(x, bottom);
      const bool planted = there == plantedAs(goal.material) || there == goal.material;
      if ((!planted && !empty(there)) || world.thingAt(x, bottom) != nullptr)
        add({.kind = Kind::dig, .at = at});
      for (auto y = bottom - 1; y >= skyOver(at); --y) {
        if (blocked(world, {x, y})) add({.kind = Kind::dig, .at = {x, y}});
      }
      // From the bottom up, as for a tower. Over a cave there's no bottom, and it holds on to what's beside
      // it.
      auto deep = under.y;
      while (deep <= bottom + deepestFill && !blocked(world, {x, deep})) ++deep;
      if (deep > under.y && deep <= bottom + deepestFill) {
        add(put({x, deep - 1}, Tile::earth));
        lack.count += static_cast<std::uint32_t>(deep - under.y - 1);
      } else if (world.front(under.x, under.y) != Tile::earth) {
        add(put(under, Tile::earth));
      }
    }
    break;
  case What::leveled:
    for (auto x = left; x <= right; ++x) {
      const Point at{x, bottom};
      if (!empty(world.front(x, bottom)) && world.front(x, bottom) != Tile::ladder)
        add({.kind = Kind::dig, .at = at});
      for (auto y = bottom - 1; y >= skyOver(at); --y) {
        if (blocked(world, {x, y})) add({.kind = Kind::dig, .at = {x, y}});
      }
      // From the bottom up, so that each has something to hold on to
      auto deep = bottom + 1;
      while (deep <= bottom + deepestFill && !blocked(world, {x, deep})) ++deep;
      if (deep == bottom + 1) continue;
      add(put({x, deep - 1}, goal.material));
      lack.count += static_cast<std::uint32_t>(deep - bottom - 2);
    }
    break;
  case What::reaped:
  case What::sown: {
    std::vector<Point> ripe, bare;
    std::int32_t growing = 0;
    eachInside([&](Point at) {
      const auto there = world.front(at.x, at.y);
      growing += there == plantedAs(goal.material) ? 1 : 0;
      if (there == goal.material) ripe.push_back(at);
      if (empty(there)) bare.push_back(at);
    });
    // By what still grows and not by what's ripe, or they'd stop halfway through the harvest
    const bool due = !ripe.empty() && 2 * growing <= goal.size.wide;
    if (want.what == What::reaped && due) {
      for (const auto at : ripe) add({.kind = Kind::dig, .at = at});
    } else if (want.what == What::sown && !due) {
      for (const auto at : bare) add({.kind = Kind::place, .at = at, .material = goal.material});
    }
    break;
  }
  }
}

bool Sim::achieved(const Job& goal) {
  return std::ranges::all_of(wantsOf(goal.kind), [&](const Want& want) {
    if (!want.needed) return true;
    Lack lack;
    addLack(goal, want, lack);
    return lack.count == 0;
  });
}

Sim::Next Sim::nextStep(Person& person, std::uint32_t number) {
  auto& goal = person.jobs.front();
  if (goal.left != 0) {
    // They'd only have to break into it, or climb up from outside, with nothing under it that they can use
    if (const auto* below = goal.part == Job::Part::work ? partBefore(goal) : nullptr; below != nullptr) {
      auto first = below->goal;
      const bool known = below->done() && !below->broken;
      if (!achieved(first)) {
        first.part = Job::Part::step;
        first.left = UINT32_MAX;
        return {.what = Next::What::step, .step = first};
      }
      if (!known) remember(first); // as it may be they who have just mended it
    }
    const auto next = towards(person, number);
    if (goal.part == Job::Part::step || next.what != Next::What::done) return next;
    remember(goal);
    goal.finish();
  }
  return tidyUp(person, number);
}

void Sim::remember(const Job& goal) {
  if (!hasDoors(goal)) return;
  const auto near = goalsNear(goal);
  const auto same = std::ranges::find_if(near, [&](auto each) { return shared[each].goal.isSame(goal); });
  auto which = static_cast<std::uint32_t>(shared.size());
  if (same != near.end()) {
    which = *same;
  } else { // as something else was wanted there since
    if (std::ranges::any_of(near, [&](auto each) { return shared[each].goal.clashes(goal); })) return;
    share({.goal = goal});
  }
  auto& known = shared[which];
  known.goal.finish();
  known.broken = false;
  known.from = 0;
}

void Sim::share(const Shared& goal) {
  shared.push_back(goal);
  list(static_cast<std::uint32_t>(shared.size() - 1));
}

void Sim::list(std::uint32_t which) {
  const auto& goal = shared[which].goal;
  const auto first = World::placeOf(goal.corner.x - 1, goal.corner.y - 1);
  const auto last = World::placeOf(goal.corner.x + goal.size.wide, goal.corner.y + goal.size.tall);
  for (auto y = first.y; y <= last.y; ++y) {
    for (auto x = first.x; x <= last.x; ++x) {
      auto& here = goalsIn[{x, y}]; // in order, as they would be once loaded
      here.insert(std::ranges::lower_bound(here, which), which);
    }
  }
}

void Sim::listAll() {
  goalsIn.clear();
  for (std::uint32_t which = 0; which < shared.size(); ++which) list(which);
}

void Sim::makeWayFor(const Job& goal) {
  // Only those around it, and what's over a field or under it, as there may be very many elsewhere
  const auto [x, y] = goal.corner;
  auto gone = goalsNear({x - 1, y - longestSide}, {x + goal.size.wide, y + goal.size.tall + longestSide});
  std::erase_if(gone, [&](auto which) { return !shared[which].goal.clashes(goal); });
  const auto unlist = [this](std::uint32_t which) {
    const auto& [corner, size] = std::tie(shared[which].goal.corner, shared[which].goal.size);
    const auto first = World::placeOf(corner.x - 1, corner.y - 1);
    const auto last = World::placeOf(corner.x + size.wide, corner.y + size.tall);
    for (auto down = first.y; down <= last.y; ++down) {
      for (auto across = first.x; across <= last.x; ++across) {
        const auto here = goalsIn.find({across, down});
        std::erase(here->second, which);
        if (here->second.empty()) goalsIn.erase(here);
      }
    }
  };
  // The last takes the place of each, from the end, so that no other has to move
  for (const auto which : std::views::reverse(gone)) {
    const auto last = static_cast<std::uint32_t>(shared.size() - 1);
    unlist(which);
    if (which != last) {
      unlist(last);
      shared[which] = std::move(shared[last]);
    }
    shared.pop_back();
    if (which != last) list(which);
  }
}

std::span<const std::uint32_t> Sim::goalsAt(Point at) const {
  const auto found = goalsIn.find(World::placeOf(at.x, at.y));
  if (found == goalsIn.end()) return {};
  return found->second;
}

std::vector<std::uint32_t> Sim::goalsNear(Point first, Point last) const {
  std::vector<std::uint32_t> found;
  const auto from = World::placeOf(first.x, first.y), to = World::placeOf(last.x, last.y);
  for (auto y = from.y; y <= to.y; ++y) {
    for (auto x = from.x; x <= to.x; ++x) {
      if (const auto here = goalsIn.find({x, y}); here != goalsIn.end())
        found.insert(found.end(), here->second.begin(), here->second.end());
    }
  }
  std::ranges::sort(found); // as one can be in several
  const auto [again, end] = std::ranges::unique(found);
  found.erase(again, end);
  return found;
}

std::vector<std::uint32_t> Sim::goalsNear(const Job& goal) const {
  const auto [x, y] = goal.corner;
  return goalsNear({x - 1, y - 1}, {x + goal.size.wide, y + goal.size.tall});
}

std::vector<Job> Sim::finished() const {
  std::vector<Job> found;
  for (const auto& each : shared) {
    if (each.done()) found.push_back(each.goal);
  }
  return found;
}

void Sim::inspect() {
  for (const auto at : world.takeTouched()) {
    for (const auto which : goalsAt(at)) {
      auto& each = shared[which];
      if (!each.done() || !each.goal.covers(at)) continue;
      if (!hasDoors(each.goal)) {
        each.goal.left = UINT32_MAX;
        each.broken = false;
      } else if (!each.broken) {
        each.broken = !achieved(each.goal);
      }
    }
  }
}

Sim::Missed Sim::missedBy(const Job& goal) {
  Missed missed;
  for (const auto& want : wantsOf(goal.kind)) {
    if (!want.needed) continue;
    Lack lack;
    addLack(goal, want, lack);
    for (const auto& job : lack.jobs) {
      if (job.isGoal()) {
        const auto inner = missedBy(job);
        missed.count += inner.count;
        missed.waits |= inner.waits;
        --lack.count;
      } else {
        missed.waits |=
            !goal.isSite() && job.places() && core::kind(job.material).rock && hoard.count(job.material) == 0;
      }
    }
    missed.count += lack.count;
  }
  return missed;
}

Sim::Next Sim::tidyUp(Person& person, std::uint32_t number) {
  auto& goal = person.jobs.front();
  std::vector<Job> ladders;
  for (const auto at : strayLadders(goal, number))
    ladders.push_back({.kind = Job::Kind::dig, .at = at, .part = Job::Part::step});
  // Those in the parts below first, as without the ones outside they may not get back in
  const auto isBelow = [&](const Job& ladder) {
    for (const auto* below = partBefore(goal); below != nullptr; below = partBefore(below->goal)) {
      if (below->goal.covers(ladder.at)) return true;
    }
    return false;
  };
  const auto outside = std::ranges::stable_partition(ladders, isBelow);
  // The furthest from the door first, as the others may be how they get there and back. It isn't worth making
  // a way to one.
  const auto door = wayIn(goal);
  auto next = nearest(person, std::span(ladders.begin(), outside.begin()), door);
  if (!next) next = nearest(person, std::span(outside), door);
  if (!next || ++goal.tries > mostTidying) return {.what = Next::What::done};
  return stepTo(person, *next);
}

void Sim::litterWith(Person& person, Point at) {
  if (world.back(at.x, at.y) != Tile::air) return; // below ground
  std::erase(person.litter, at);                   // as someone else may have taken it away since
  if (person.litter.size() == mostLitter) person.litter.erase(person.litter.begin());
  person.litter.push_back(at);
}

void Sim::tidyWay(Person& person, std::uint32_t number) {
  person.tidying = false;
  if (person.posted) return;
  const auto isLitter = [&](Point at) {
    const auto [x, y] = at;
    const auto what = world.front(x, y);
    if (world.changedBy(x, y) != number || (what != Tile::ladder && !core::kind(what).solid)) return false;
    // Nor what holds something up
    const auto over = world.front(x, y - 1);
    if (over == Tile::trunk || isYoung(over) || over == Tile::grain || world.thingAt(x, y - 1) != nullptr)
      return false;
    return !stays(at) &&
           std::ranges::none_of(goalsAt(at), [&](auto which) { return shared[which].goal.covers(at); });
  };
  while (!person.litter.empty()) {
    const auto at = person.litter.back();
    person.litter.pop_back(); // they try each only once
    if (!isLitter(at)) continue;
    // The last first, as the rest may be how they get there. Others have often taken away what they came by,
    // and then it stays, as making a way there would leave more behind than it takes back.
    const Job dig{.kind = Job::Kind::dig, .at = at};
    const auto near = nearest(person, std::span(&dig, 1));
    if (near) {
      person.jobs.push_back({.kind = Job::Kind::walk, .at = near->from});
      person.jobs.push_back(dig);
      person.tidying = true;
      startOver(person);
    }
    return; // having looked for a way once
  }
}

void Sim::pullUp(Person& person, std::uint32_t number, Point from) {
  const auto goal = std::ranges::find_if(
      person.jobs, [](const Job& job) { return job.isGoal() && job.part != Job::Part::step; });
  const Point top{from.x, from.y + 1};
  if (goal == person.jobs.end() || person.at.x == from.x || climbs(world, from) ||
      world.front(top.x, top.y) != Tile::ladder || stays(top))
    return;
  const bool fromRight = isFromRight(*goal);
  const auto beyond = fromRight ? goal->corner.x - 1 : goal->corner.x + goal->size.wide;
  const bool behind = fromRight ? from.x <= beyond : from.x >= beyond;
  if (!behind || std::abs(from.x - beyond) > surroundings || world.changedBy(top.x, top.y) != number) return;
  bool used = taken(from, number);
  for (auto y = top.y; climbs(world, {top.x, y}); ++y) used |= taken({top.x, y}, number);
  if (!used) lower(person, number, from);
}

std::optional<Sim::Near> Sim::spareLadder(const Person& person, std::uint32_t number, const Job& goal,
                                          std::int32_t column) {
  std::vector<Job> spare;
  for (auto x = goal.corner.x; x < goal.corner.x + goal.size.wide; ++x) {
    if (x == column) continue;
    for (auto y = goal.corner.y; y < goal.corner.y + goal.size.tall; ++y) {
      if (world.front(x, y) != Tile::ladder) continue;
      const bool kept = stays({x, y});
      const auto top = y;
      bool used = false;
      for (; world.front(x, y) == Tile::ladder; ++y)
        used |= taken({x, y}, number) || taken({x, y - 1}, number);
      if (used || kept) continue;
      for (auto each = top; each < y; ++each)
        spare.push_back({.kind = Job::Kind::dig, .at = {x, each}, .part = Job::Part::step});
    }
  }
  return nearest(person, spare);
}

Sim::Next Sim::towards(Person& person, std::uint32_t number) {
  using Kind = Job::Kind;
  using What = Next::What;
  auto& goal = person.jobs.front();
  const auto [left, top] = goal.corner;
  const auto [wide, tall] = goal.size;
  const auto right = left + wide - 1, bottom = top + tall - 1;
  const auto inside = [&](Point at) {
    return at.x >= left && at.x <= right && at.y >= top && at.y <= bottom;
  };
  const auto step = [](Job job) {
    job.part = Job::Part::step;
    return Next{.what = What::step, .step = job};
  };

  // What's left to do, a stage at a time. Anything in an earlier one counts for more than all of the next.
  // Ground is made level with earth once there's no more stone, as either will do
  auto wanted = goal;
  if (goal.isSite() && !person.carried.has(goal.material) && hoard.count(goal.material) == 0)
    wanted.material = Tile::earth;
  std::vector<Lack> stages(1);
  for (const auto& want : wantsOf(goal.kind)) {
    if (want.then) stages.emplace_back();
    addLack(wanted, want, stages.back());
    stages.back().needed |= want.needed;
  }
  std::uint32_t toDo = 0;
  for (const auto& stage : stages) toDo = toDo * (static_cast<std::uint32_t>(wide * tall) + 1) + stage.count;
  if (toDo == 0) return {.what = What::done};
  const auto now = std::ranges::find_if(stages, [](const Lack& stage) { return !stage.jobs.empty(); });
  if (now == stages.end()) return {.what = What::stuck};
  auto& todo = now->jobs;
  // When there's no more they can do, it's as good as done if all it needs is so
  const bool lacking =
      std::ranges::any_of(stages, [](const Lack& stage) { return stage.needed && stage.count > 0; });
  const auto noMore = lacking ? What::stuck : What::done;
  if (const auto inner = std::ranges::find_if(todo, &Job::isGoal); inner != todo.end()) return step(*inner);
  // Out with what's in the way first
  std::ranges::stable_partition(todo, [](const Job& job) { return job.kind == Kind::dig; });

  const auto ready = [&](const Job& job) {
    return job.kind == Kind::dig ||
           (job.kind == Kind::wall ? hasWallSpot(job.at) : hasSpot(job.material, job.at));
  };
  const auto claimed = claims(goal, number);
  // Others may still need what the next stage would change, such as the ladders
  if (now != stages.begin() && std::ranges::any_of(claimed, [&](const Job& claim) {
        return !std::ranges::contains(todo, claim.at, &Job::at);
      }))
    return {.what = What::wait};
  const auto isClaimed = [&](const Job& job) {
    return std::ranges::any_of(claimed, [&](const Job& claim) {
      // One of a thing is enough, wherever it goes
      return claim.at == job.at ||
             (claim.kind == Kind::place && isThing(claim.material) && claim.material == job.material);
    });
  };
  std::vector<Job> able;
  std::ranges::copy_if(todo, std::back_inserter(able),
                       [&](const Job& job) { return ready(job) && !isClaimed(job); });
  if (able.empty()) return {.what = claimed.empty() ? noMore : What::wait};
  // The nearest they can get to, or else the first there is, to find a way to. Digging comes before the rest,
  // then what they have the material for, then earth, which is everywhere, and last what they'd have to go
  // for.
  const auto trouble = [&](const Job& job) {
    if (job.kind == Kind::dig) return 0;
    if (person.carried.has(job.material)) return 1;
    return job.material == Tile::earth ? 2 : 3;
  };
  std::ranges::stable_sort(able, std::ranges::less{}, trouble);
  std::optional<Near> near;
  for (auto from = able.begin(); from != able.end() && !near;) {
    const auto to = std::ranges::find_if(from, able.end(),
                                         [&](const Job& job) { return trouble(job) != trouble(*from); });
    near = nearest(person, std::span(from, to));
    from = to;
  }
  const auto* next = near ? &near->job : &able.front();

  if (toDo < goal.left) {
    goal.left = toDo;
    goal.tries = 0;
  } else if (++goal.tries > 60 + 4 * static_cast<std::uint32_t>(tall)) { // enough to climb up, or go for wood
    const bool without = next->kind != Kind::dig && !person.carried.has(next->material);
    return {.what = noMore, .lacks = without ? next->material : Tile::air};
  }

  const auto get = [&](Tile what) {
    const auto job = obtain(person, what, now->needed);
    return job ? step(*job) : Next{.what = noMore, .lacks = job.error()};
  };
  if (next->kind != Kind::dig && next->material == Tile::grain) {
    const auto needed = static_cast<std::uint32_t>(std::ranges::count(todo, Tile::grain, &Job::material));
    // Once some of it grows, that gives enough for the rest, so they don't go far
    const bool grows = std::cmp_less(needed, wide);
    if (const auto seed = seedFor(person, needed, !grows)) return step(*seed);
    if (!person.carried.has(Tile::grain))
      return grows ? Next{.what = What::done} : Next{.what = noMore, .lacks = Tile::grain};
  } else if (next->kind != Kind::dig && !person.carried.has(next->material)) {
    return get(next->material);
  }
  if (near) return stepTo(person, *near);
  if (goal.isField() || goal.isSite()) {
    if (next->kind == Kind::dig) return step(*next); // which digs its own way
    // To the nearest place that's level with it, or if there's none yet, wherever the ground is
    for (const bool level : {true, false}) {
      for (auto away = 0; away <= wide; ++away) {
        for (const auto x : {next->at.x - away, next->at.x + away}) {
          if (x < left - 1 || x > right + 1) continue;
          const auto foot = level ? Point{x, bottom} : footIn(x);
          if (foot != person.at && !blocked(world, foot) && stands(world, foot))
            return step({.kind = Kind::walk, .at = foot});
        }
      }
    }
    return {.what = noMore};
  }
  // From inside they can get to all of it, with a ladder for what's high up
  if (!inside(person.at)) {
    std::optional<Point> entry;
    const bool fromRight = isFromRight(goal);
    for (auto in = 0; in < wide; ++in) {
      Point at{fromRight ? right - in : left + in, bottom};
      while (at.y > top && blocked(world, at)) --at.y;
      if (blocked(world, at)) continue;
      if (!entry) entry = at;
      if (!stands(world, at)) continue; // or they'd fall out of it again
      entry = at;
      break;
    }
    if (entry) return step({.kind = Kind::walk, .at = *entry});
    return next->kind == Kind::dig ? step(*next) : Next{.what = noMore}; // which digs its own way
  }
  // It's too high, so they put up a ladder under it, or beside that if something's in the way
  const auto under = std::clamp(next->at.x, left, right);
  for (const auto x : {under, under - 1, under + 1}) {
    if (x < left || x > right) continue;
    Point rung{x, bottom};
    while (rung.y >= top && climbs(world, rung)) --rung.y;
    if (rung.y < top || !hasSpot(Tile::ladder, rung)) continue;
    const Job climb{.kind = Kind::place, .at = rung, .material = Tile::ladder};
    if (!nearest(person, std::span(&climb, 1))) continue;
    if (person.carried.has(Tile::ladder)) return step(climb);
    const auto spare = spareLadder(person, number, goal, x);
    return spare ? stepTo(person, *spare) : get(Tile::ladder);
  }
  // With a bed or the like in the way of that, it comes down for now, as what needs it puts it back
  for (const auto x : {under, under - 1, under + 1}) {
    if (x < left || x > right) continue;
    Point rung{x, bottom};
    while (rung.y >= top && climbs(world, rung)) --rung.y;
    if (rung.y < top || world.thingAt(rung.x, rung.y) == nullptr) continue;
    const Job clear{.kind = Kind::dig, .at = rung};
    if (const auto there = nearest(person, std::span(&clear, 1))) return stepTo(person, *there);
  }
  return next->kind == Kind::dig ? step(*next) : Next{.what = noMore};
}

}
