// Goals: jobs that say how the world should be, and not what to do. What each one wants is a list in
// goals.hpp. Whenever someone comes to one, it looks at the world and puts the next step towards it in front,
// which is a job like any other, and can be another goal. So nothing keeps a plan. Several can work on the
// same one, and it copes with whatever changes.
#include "goals.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <span>
#include <vector>

namespace core {

namespace {

constexpr std::size_t largestRoom = 400; // tiles, or it's just part of a cave

/** Whether a tile is in the ring around what a build job makes, which is its floor, walls and roof */
bool around(const Job& job, Point at) {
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

Point Job::door() const {
  return {fromRight ? corner.x + size.wide : corner.x - 1, corner.y + size.tall - 1};
}

bool Job::doorway(Point tile) const {
  const auto foot = door();
  return isGoal() && tile.x == foot.x && tile.y <= foot.y && tile.y > foot.y - core::kind(Tile::door).tall;
}

bool Job::covers(Point tile) const {
  const bool inside = tile.x >= corner.x && tile.x < corner.x + size.wide && tile.y >= corner.y &&
                      tile.y < corner.y + size.tall;
  return isGoal() && (inside || around(*this, tile));
}

bool Job::keeps(Point tile) const { return isGoal() && around(*this, tile) && !doorway(tile); }

bool Sim::hasDoor(const Job& job) {
  const auto at = job.door();
  const auto* thing = world.thingAt(at.x, at.y);
  return thing != nullptr && thing->what == Tile::door && Point{thing->x, thing->y} == at;
}

std::optional<Room> Sim::roomAt(Point at) {
  const auto isDoor = [this](Point where) {
    const auto* thing = world.thingAt(where.x, where.y);
    return thing != nullptr && thing->what == Tile::door;
  };
  if (blocked(world, at) || isDoor(at)) return std::nullopt;
  Room room;
  std::vector<Point> doors;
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
      } else if (!std::ranges::contains(room.tiles, side)) {
        room.tiles.push_back(side);
      }
    }
  }
  if (doors.empty()) return std::nullopt;
  room.doors = static_cast<std::uint32_t>(doors.size());
  return room;
}

std::optional<Job> Sim::obtain(const Person& person, Tile what) {
  const auto step = [](Job job) {
    job.part = Job::Part::step;
    return job;
  };
  const auto& bag = person.carried;
  const auto* recipe = recipeFor(what);
  if (recipe != nullptr && bag.canMake(*recipe))
    return step({.kind = Job::Kind::make, .at = person.at, .material = what});
  const Job unload{.kind = Job::Kind::unload, .at = home};
  if (hoard.count(what) > 0)
    return step(bag.hasRoom(what) ? Job{.kind = Job::Kind::fetch, .at = home, .material = what} : unload);
  if (recipe != nullptr) {
    std::optional<Job> first;
    for (const auto& part : recipe->from) {
      if (bag.count(part.what) >= part.needs) continue;
      const auto job = obtain(person, part.what);
      if (!job) return std::nullopt; // so there's no use in getting the rest
      if (!first) first = job;
    }
    return first ? first : step(unload); // as all that's missing is room for it
  }
  if (what != Tile::trunk) return std::nullopt;
  if (!bag.hasRoom(what)) return step(unload);
  const auto tree = nearestTree(person.at);
  return tree ? std::optional(step({.kind = Job::Kind::gather, .at = *tree})) : std::nullopt;
}

const Job* Sim::nearest(const Person& person, std::span<const Job> jobs) {
  const Job* found = nullptr;
  if (jobs.empty()) return found;
  // Most of the tiles it looks at are near none of them
  const auto [left, right] =
      std::ranges::minmax(jobs | std::views::transform([](const Job& job) { return job.at.x; }));
  const auto [top, bottom] =
      std::ranges::minmax(jobs | std::views::transform([](const Job& job) { return job.at.y; }));
  search.find(world, person.at, jobs.front().at, [&](Point from) {
    if (from.x < left - 1 || from.x > right + 1 || from.y < top - 1 || from.y > bottom + 1) return false;
    for (const auto& job : jobs) {
      if (!placesFrom(world, from, job.at, job.kind == Job::Kind::place ? job.material : Tile::air)) continue;
      found = &job;
      return true;
    }
    return false;
  });
  return found;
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
  const auto inTheWay = [&](Point at) { return !empty(world.front(at.x, at.y)) && !climbs(world, at); };

  switch (want.what) {
  case What::closed: {
    // A corner that's closed off already can't be reached, and nothing gets in by it
    const auto closedOff = [&](Point at) {
      const Point beside{std::clamp(at.x, left, right), at.y}, over{at.x, std::clamp(at.y, top, bottom)};
      return beside.x != at.x && over.y != at.y && blocked(world, beside) && blocked(world, over);
    };
    for (const auto at : shellOf(goal)) {
      if (!blocked(world, at) && !closedOff(at)) add(put(at, goal.material));
    }
    break;
  }
  case What::open:
    eachInside([&](Point at) {
      if (inTheWay(at) && core::kind(world.front(at.x, at.y)).digging > 0) add({.kind = Kind::dig, .at = at});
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
  case What::bare:
    eachInside([&](Point at) {
      if (climbs(world, at)) add({.kind = Kind::dig, .at = at});
    });
    break;
  case What::has: {
    if (want.thing == Tile::door) {
      if (hasDoor(goal)) break;
      const auto foot = goal.door();
      const auto lower = put(foot, Tile::door), upper = put({foot.x, foot.y - 1}, Tile::door);
      add(lower.kind == Kind::place && upper.kind == Kind::dig ? upper : lower);
      break;
    }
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
                    .fromRight = goal.fromRight};
    if (!achieved(inner)) add(inner);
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
  std::vector<Lack> stages(1);
  for (const auto& want : wantsOf(goal.kind)) {
    if (want.then) stages.emplace_back();
    addLack(goal, want, stages.back());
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
  // The nearest they can get to, or else the first there is, to find a way to. Digging comes before the rest.
  const auto digs = std::ranges::count(able, Kind::dig, &Job::kind);
  const auto* near = nearest(person, std::span(able).first(static_cast<std::size_t>(digs)));
  if (near == nullptr) near = nearest(person, std::span(able).subspan(static_cast<std::size_t>(digs)));
  const auto* next = near != nullptr ? near : &able.front();

  if (toDo < goal.left) {
    goal.left = toDo;
    goal.tries = 0;
  } else if (++goal.tries > 40 + 4 * static_cast<std::uint32_t>(tall)) { // enough to climb up, or go for wood
    return {.what = noMore};
  }

  const auto get = [&](Tile what) {
    const auto job = obtain(person, what);
    return job ? step(*job) : Next{.what = noMore};
  };
  if (next->kind != Kind::dig && !person.carried.has(next->material)) return get(next->material);
  if (near != nullptr) return step(*next);
  // From inside they can get to all of it, with a ladder for what's high up
  if (!inside(person.at)) {
    for (auto in = 0; in < wide; ++in) {
      Point entry{goal.fromRight ? right - in : left + in, bottom};
      while (entry.y > top && blocked(world, entry)) --entry.y;
      if (!blocked(world, entry)) return step({.kind = Kind::walk, .at = entry});
    }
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
    if (nearest(person, std::span(&climb, 1)) == nullptr) continue;
    return person.carried.has(Tile::ladder) ? step(climb) : get(Tile::ladder);
  }
  return next->kind == Kind::dig ? step(*next) : Next{.what = noMore};
}

}
