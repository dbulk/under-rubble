// The mine: ways underground that miners share. One shaft goes down near the chest, with level tunnels off it
// to both sides, far enough apart that they don't see the same rock twice. From those, miners dig to what
// they see, by steps, shafts and short tunnels, in the mix that takes the least time. Each part is a goal
// like a room is, so mending it and sharing the work is nothing new.
#include "generate.hpp"
#include "goals.hpp"
#include "paths.hpp"
#include "sim.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <vector>

namespace core {

namespace {

constexpr std::int32_t stretch = 8;                  // tiles to each part of the shaft and of a tunnel
constexpr std::int32_t height = 2;                   // of a tunnel
constexpr std::int32_t between = 2 * usualSight;     // rows from one tunnel to the next
constexpr std::int32_t nearestPit = 4;               // columns from the chest, so that people can get to it
constexpr std::int32_t furthestPit = 64;             // and where they stop looking
constexpr std::int32_t withinReach = 3;              // steps to dig without making a way first
constexpr std::uint32_t mostAtOnce = 3 * mostInSlot; // of one material, on one trip
constexpr std::int32_t veinReach = 4;                // tiles each way that count as the same vein
constexpr std::uint32_t tripsBy = 4;                 // times someone goes each way by a way to a vein
constexpr std::uint32_t ladderTakes = 9;             // ticks to get one and put it up
constexpr std::uint32_t fewestLadders = 5;           // to go down with
constexpr std::uint32_t rockTakes = 18;              // ticks to dig a tile, about
constexpr std::uint32_t settling = 20; // in the chest already, before how many there are matters

/** What miners look for, and how much one is worth next to a stone. Rarer ones are worth more. */
struct Sought {
  Tile what;
  std::uint32_t worth;
};
constexpr auto sought =
    std::to_array<Sought>({{Tile::stone, 1}, {Tile::coal, 2}, {Tile::copper, 3}, {Tile::iron, 6}});

Job shaftFrom(Point top, std::int32_t tall) {
  return {.kind = Job::Kind::shaft,
          .at = top,
          .material = Tile::ladder,
          .corner = top,
          .size = {1, tall},
          .openings = {{Tile::air, {top.x, top.y - 1}}}};
}

/** A level tunnel, from the tile it leads on from */
Job tunnelFrom(Point from, bool right, std::int32_t wide) {
  const Point corner{right ? from.x + 1 : from.x - wide, from.y - height + 1};
  return {.kind = Job::Kind::tunnel,
          .at = corner,
          .material = Tile::earth,
          .corner = corner,
          .size = {wide, height},
          .openings = {{Tile::air, from}}};
}

/** Steps down or up, from the tile they lead on from */
Job stepsFrom(Point from, bool right, bool down, std::int32_t wide) {
  const Point corner{right ? from.x + 1 : from.x - wide, down ? from.y - 1 : from.y - wide - 2};
  return {.kind = Job::Kind::steps,
          .at = corner,
          .material = Tile::earth,
          .corner = corner,
          .size = {wide, wide + 2},
          .openings = {{Tile::air, from}}};
}

/** Where a part ends, to go on from */
Point endOf(const Job& part) {
  const auto from = part.openings.front().at;
  if (part.kind == Job::Kind::shaft) return {part.corner.x, part.corner.y + part.size.tall - 1};
  const auto x = from.x < part.corner.x ? part.corner.x + part.size.wide - 1 : part.corner.x;
  return {x, part.footIn(x)};
}

/** The tile of the ways everyone uses that's nearest to another, for a shaft or a tunnel */
Point nearestIn(const Job& part, Point to) {
  const auto [left, top] = part.corner;
  if (part.kind == Job::Kind::shaft) return {left, std::clamp(to.y, top, top + part.size.tall - 1)};
  const auto x = std::clamp(to.x, left, left + part.size.wide - 1);
  return {x, part.footIn(x)};
}

std::int32_t stepsApart(Point one, Point other) {
  return std::abs(one.x - other.x) + std::abs(one.y - other.y);
}

}

std::optional<Point> Sim::pitHead() {
  for (auto away = nearestPit; away <= furthestPit; ++away) {
    for (const auto x : {home.x + away, home.x - away}) {
      // One that was started, though the ground around it may have changed since
      const auto level = surface(world.from(), x);
      for (const auto which : goalsNear({x, level - 8}, {x, level + 8})) {
        const auto& goal = shared[which].goal;
        if (goal.kind == Job::Kind::shaft && goal.corner.x == x && partBefore(goal) == nullptr)
          return goal.corner;
      }
    }
  }
  for (auto away = nearestPit; away <= furthestPit; ++away) {
    for (const auto x : {home.x + away, home.x - away}) {
      const auto foot = footIn(x);
      const Point top{x, foot.y + 1};
      if (world.front(foot.x, foot.y) != Tile::air || !vacant(foot) || !canDig(top)) continue;
      const auto shaft = shaftFrom(top, stretch);
      const auto near = goalsNear({x - 2, top.y - 4}, {x + 2, top.y + stretch});
      const auto inTheWay = [&](const Job& goal) {
        return goal.clashes(shaft) || goal.covers(foot) || goal.covers(top);
      };
      if (std::ranges::none_of(near, [&](auto which) { return inTheWay(shared[which].goal); }) &&
          !isBuiltUp(foot))
        return top;
    }
  }
  return std::nullopt;
}

Sim::Mine Sim::mine() {
  Mine found;
  const auto top = pitHead();
  if (!top) return found;
  const auto inTheWay = [this](const Job& part) {
    return std::ranges::any_of(goalsNear(part), [&](auto which) { return shared[which].goal.clashes(part); });
  };
  /** Goes on from one part to the next as far as they're done, and notes the one after that */
  const auto follow = [&](Job part, std::int32_t away, std::int32_t each, const auto& following) {
    while (true) {
      const auto* there = known(part);
      if (there == nullptr) {
        if (!inTheWay(part)) found.next.push_back({.part = part, .away = away});
        return;
      }
      if (!there->done()) return;
      found.done.push_back({.part = part, .away = away});
      away += each;
      part = following(part);
    }
  };
  follow(shaftFrom(*top, stretch), 0, stretch, [](const Job& part) {
    const auto end = endOf(part);
    return shaftFrom({end.x, end.y + 1}, stretch);
  });
  const auto deep = static_cast<std::int32_t>(found.done.size()) * stretch;
  for (auto row = usualSight; row < deep; row += between) {
    for (const bool right : {true, false}) {
      follow(tunnelFrom({top->x, top->y + row}, right, stretch), row, stretch,
             [right](const Job& part) { return tunnelFrom(endOf(part), right, stretch); });
    }
  }
  return found;
}

std::vector<Job> Sim::linkTo(const Job& part, Point to, std::uint32_t judgment) {
  const auto from = nearestIn(part, to);
  if (stepsApart(from, to) <= withinReach) return {};
  const auto down = to.y - from.y;
  const bool level = part.kind == Job::Kind::tunnel;
  const auto left = part.corner.x, right = left + part.size.wide - 1;
  const auto begins = part.openings.front().at;
  std::vector<Job> best;
  std::uint32_t least = UINT32_MAX;
  const auto weigh = [&](std::vector<Job> ways, std::int32_t digs, std::int32_t ladders, std::int32_t walks) {
    const auto once =
        static_cast<std::uint32_t>(digs) * rockTakes + static_cast<std::uint32_t>(ladders) * ladderTakes;
    const auto takes =
        once + 2 * tripsBy * static_cast<std::uint32_t>(walks) * walking * judgment / usualJudgment;
    if (takes < least) {
      least = takes;
      best = std::move(ways);
    }
  };
  const auto inTheWay = [this](const Job& each) {
    return std::ranges::any_of(goalsNear(each), [&](auto which) { return shared[which].goal.clashes(each); });
  };
  for (const bool toRight : {true, false}) {
    const auto way = toRight ? 1 : -1;
    // So many steps, and then straight on for the rest, to next to it
    for (std::int32_t steps = 0; steps <= usualSight; ++steps) {
      if (steps == 1) continue; // which is no shorter than going around
      std::vector<Job> ways;
      if (level) {
        const Point leaves{to.x - way * steps, from.y};
        // Steps start a few rungs down, or they'd take away the floor of the tunnel
        const auto rungs = steps > 0 ? headroom : 0;
        const auto rest = down - rungs - steps - 1;
        if (leaves.x < left || leaves.x > right || rest < 0) continue;
        if (steps > 0) {
          ways.push_back(shaftFrom({leaves.x, from.y + 1}, rungs));
          ways.push_back(stepsFrom({leaves.x, from.y + rungs}, toRight, true, steps));
        }
        if (rest > 0) ways.push_back(shaftFrom({to.x, from.y + rungs + steps + 1}, rest));
        if (ways.empty() || std::ranges::any_of(ways, inTheWay)) continue;
        weigh(std::move(ways), 3 * steps + rungs + rest, rungs + rest,
              std::abs(leaves.x - begins.x) + rungs + steps + rest);
      } else if ((to.x - from.x) * way > 0) {
        const Point leaves{from.x, to.y - steps};
        const auto rest = std::abs(to.x - from.x) - 1 - steps;
        if (leaves.y < part.corner.y || leaves.y > part.corner.y + part.size.tall - 1 || rest < 0) continue;
        if (steps > 0) ways.push_back(stepsFrom(leaves, toRight, true, steps));
        if (rest > 0) ways.push_back(tunnelFrom({from.x + way * steps, to.y}, toRight, rest));
        if (ways.empty() || std::ranges::any_of(ways, inTheWay)) continue;
        weigh(std::move(ways), 3 * steps + height * rest, 0, leaves.y - begins.y + steps + rest);
      }
    }
  }
  return best;
}

std::optional<Point> Sim::nearestWay(const Person& person) const {
  std::optional<Point> nearest;
  const auto [x, y] = person.at;
  const auto see = person.sight;
  for (const auto which : goalsNear({x - see, y - see}, {x + see, y + see})) {
    const auto& each = shared[which];
    if (!each.goal.isWay() || !each.done() || each.broken) continue;
    if (each.goal.covers(person.at) && !each.goal.keeps(person.at)) return std::nullopt;
    const auto at = nearestIn(each.goal, person.at);
    if (stepsApart(at, person.at) <= see &&
        (!nearest || stepsApart(at, person.at) < stepsApart(*nearest, person.at)))
      nearest = at;
  }
  return nearest;
}

std::vector<Job> Sim::mining(const Person& person) {
  const auto ways = mine();
  if (ways.done.empty() && ways.next.empty()) return {};
  const auto asked = wanted();
  const auto top = ways.done.empty() ? ways.next.front().part.corner : ways.done.front().part.corner;

  // One miner to a vein
  const auto taken = [this](Point at, Tile what) {
    return std::ranges::any_of(gatherers, [&](std::uint32_t number) {
      return std::ranges::any_of(people[number - 1].jobs, [&](const Job& job) {
        return job.finds() && job.material == what && std::abs(job.at.x - at.x) <= veinReach &&
               std::abs(job.at.y - at.y) <= veinReach;
      });
    });
  };
  // The nearest of each that can be seen from the mine
  struct Seen {
    std::optional<Point> at;
    std::int32_t away = INT32_MAX;
    const Job* from = nullptr;
  };
  std::array<Seen, sought.size()> seen{};
  for (const auto& [part, away] : ways.done) {
    const auto [left, high] = part.corner;
    for (auto y = high - person.sight; y < high + part.size.tall + person.sight; ++y) {
      for (auto x = left - person.sight; x < left + part.size.wide + person.sight; ++x) {
        const auto there = std::ranges::find(sought, world.front(x, y), &Sought::what);
        if (there == sought.end()) continue;
        auto& best = seen.at(static_cast<std::size_t>(there - sought.begin()));
        const auto leaves = nearestIn(part, {x, y});
        const auto steps = away + stepsApart(part.openings.front().at, leaves) + stepsApart(leaves, {x, y});
        if (steps >= best.away || !isLoose(there->what, {x, y}) || taken({x, y}, there->what)) continue;
        best = {.at = Point{x, y}, .away = steps, .from = &part};
      }
    }
  }

  // What's worth the most for the time it takes, and before that whatever someone is waiting for
  struct Plan {
    std::uint64_t worth = 0;
    std::vector<Job> jobs;
  };
  Plan best;
  for (std::size_t i = 0; i < sought.size(); ++i) {
    const auto [what, worth] = sought.at(i);
    std::uint64_t has = hoard.count(what);
    for (const auto number : gatherers) {
      for (const auto& job : people[number - 1].jobs) {
        if (job.finds() && job.material == what) has += job.left;
      }
    }
    const auto weigh = [&](std::uint64_t takes) {
      const auto much = std::uint64_t{worth} * 1'000'000'000 / ((has + settling) * (takes + 1));
      return asked == what ? much + (std::uint64_t{1} << 60) : much;
    };
    if (const auto& [at, away, from] = seen.at(i); at) {
      const auto each =
          weigh(static_cast<std::uint64_t>(away) * 2 * walking + std::uint64_t{rockTakes} * mostInSlot);
      if (each <= best.worth) continue;
      std::uint32_t there = 0;
      for (auto y = at->y - veinReach; y <= at->y + veinReach; ++y) {
        for (auto x = at->x - veinReach; x <= at->x + veinReach; ++x) there += isLoose(what, {x, y}) ? 1 : 0;
      }
      auto jobs = linkTo(*from, *at, person.judgment);
      jobs.push_back(
          {.kind = Job::Kind::walk, .at = jobs.empty() ? nearestIn(*from, *at) : endOf(jobs.back())});
      jobs.push_back(
          {.kind = Job::Kind::gather, .at = *at, .material = what, .left = std::min(there, mostAtOnce)});
      best = {.worth = each, .jobs = std::move(jobs)};
      continue;
    }
    // Or some more of the mine, as near as there is, where there could be some in sight
    const auto from = shallowest(what) - person.sight;
    const Reached* next = nullptr;
    for (const auto& each : ways.next) {
      const bool sinks = each.part.kind == Job::Kind::shaft;
      if (!sinks && each.part.corner.y - top.y < from) continue;
      if (next == nullptr || each.away < next->away) next = &each;
    }
    if (next == nullptr) continue;
    const auto deeper = std::max(from - (next->part.corner.y - top.y), 0);
    const auto each = weigh(static_cast<std::uint64_t>(next->away + deeper + stretch) * 2 * walking +
                            static_cast<std::uint64_t>(deeper + 2 * stretch) * (rockTakes + ladderTakes));
    if (each > best.worth) best = {.worth = each, .jobs = {next->part}};
  }
  // With something to climb by, as they mostly end up under the way back
  if (!best.jobs.empty() && person.carried.count(Tile::ladder) < fewestLadders) {
    const auto& recipe = *recipeFor(Tile::ladder);
    const auto wood = recipe.from.front().needs;
    if (hoard.count(Tile::ladder) > 0) {
      best.jobs.insert(best.jobs.begin(), {.kind = Job::Kind::fetch, .at = home, .material = Tile::ladder});
    } else if (person.carried.count(Tile::trunk) >= wood || hoard.count(Tile::trunk) >= wood) {
      best.jobs.insert(best.jobs.begin(), {.kind = Job::Kind::make, .at = home, .material = Tile::ladder});
      if (person.carried.count(Tile::trunk) < wood)
        best.jobs.insert(best.jobs.begin(),
                         {.kind = Job::Kind::fetch, .at = home, .material = Tile::trunk, .left = wood});
    } else {
      return {{.kind = Job::Kind::gather, .at = home, .material = Tile::trunk, .left = mostInSlot}};
    }
  }
  return best.jobs;
}

}
