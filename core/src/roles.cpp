// How people choose what to do by themselves, which goes only by the lists in roles.hpp. They read what the
// society keeps count of, and never go through everyone. What others are seeing to already counts as done, so
// they don't all run at the same thing.
#include "roles.hpp"

#include "generate.hpp"
#include "goals.hpp"
#include "sim.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace core {

namespace {

constexpr std::uint32_t everyone = 1000;                     // how short they are when nobody has any
constexpr std::uint32_t afterGivingUp = 60 * ticksPerSecond; // ticks, before they take on something else
constexpr std::uint32_t enoughToShare = 14; // things missing from a goal, for each one more to join in
constexpr std::int32_t roomToShare =
    24; // tiles inside it, for each one more, or they'd be in each other's way
constexpr std::int32_t clearOfChest = 6;    // columns, so that people can get to it
constexpr std::int32_t apart = 4;           // columns between two pairs of towers, to get past
constexpr std::int32_t furthestSite = 2048; // columns from the chest
constexpr std::uint32_t climbing = 100;     // how much a row up counts for next to a column along, in percent
constexpr std::uint32_t furthestAhead = 200; // floors to look into, before they wait for one that's ready
constexpr std::int32_t groundMoves = 8;      // rows up or down that the ground may have moved
constexpr std::int32_t steepest = 1; // rows that the ground may rise or fall from one end to the other

/** Whether something would be in the way of what's to go in a size, with room to get past. A stairwell stands
 * for both of its towers, as one of them may still be to come. */
bool crowds(const Job& goal, Point corner, Size size, std::int32_t pair) {
  // A mine only has to stay out from under their walls
  if (goal.isWay())
    return corner.x - 1 < goal.corner.x + goal.size.wide && goal.corner.x < corner.x + size.wide + 1 &&
           goal.corner.y <= corner.y + size.tall + 1;
  const bool stairs = goal.kind == Job::Kind::stairs;
  const auto left = stairs ? goal.corner.x - pair / 2 : goal.corner.x;
  const auto wide = stairs ? pair : goal.size.wide;
  return corner.x - apart < left + wide + 1 && left - 1 < corner.x + size.wide + apart &&
         corner.y - 1 <= goal.corner.y + goal.size.tall && goal.corner.y - 1 <= corner.y + size.tall;
}

/** How wide two towers are, from the inside of one to that of the other: a wall each, and the stairwell */
constexpr std::int32_t pairOf(Size floor) { return 2 * floor.wide + 3; }
/** Rows from one floor to the next */
constexpr std::int32_t riseOf(Size floor) { return floor.tall + 1; }

}

std::vector<Job> Sim::underway() {
  std::vector<Job> found;
  std::erase_if(building, [&](std::uint32_t number) {
    bool any = false;
    for (const auto& job : people[number - 1].jobs) {
      if (!job.isUnderway()) continue;
      any = true;
      if (std::ranges::none_of(found, [&job](const Job& each) { return each.isSame(job); }))
        found.push_back(job);
    }
    return !any;
  });
  return found;
}

Sim::Society Sim::society() {
  Society found{.people = living, .beds = static_cast<std::uint32_t>(world.all(Tile::bed).size())};
  for (const auto& goal : underway()) {
    if (!provides(goal.kind, Tile::bed)) continue;
    bool there = false;
    for (auto y = goal.corner.y; y < goal.corner.y + goal.size.tall; ++y) {
      for (auto x = goal.corner.x; x < goal.corner.x + goal.size.wide; ++x) {
        const auto* thing = world.thingAt(x, y);
        there |= thing != nullptr && thing->what == Tile::bed;
      }
    }
    if (!there) ++found.bedsComing; // or it's one of those there are
  }
  return found;
}

std::uint32_t Sim::missingOf(const Care& care) {
  switch (care.what) {
  case Care::What::beds: {
    const auto now = society();
    const auto has = now.beds + now.bedsComing;
    return now.people - std::min(has, now.people);
  }
  case Care::What::ores: return living; // there's never enough
  }
  return 0;
}

std::uint32_t Sim::shortOf(const Care& care) {
  const auto missing = missingOf(care);
  if (missing == 0) return 0;
  return std::max<std::uint32_t>(1, static_cast<std::uint32_t>(std::uint64_t{missing} * everyone / living));
}

std::optional<Point> Sim::cornerAt(std::int32_t left, Size size) {
  const auto right = left + size.wide - 1;
  // With the walls, and a step outside them for the door
  auto highest = footIn(left - 2).y, lowest = highest;
  for (auto x = left - 2; x <= right + 2; ++x) {
    const auto foot = footIn(x);
    highest = std::min(highest, foot.y);
    lowest = std::max(lowest, foot.y);
    if (lowest - highest > steepest || !canDig({x, foot.y + 1})) return std::nullopt;
  }
  const Point corner{left, lowest - size.tall + 1};
  for (auto x = left - 1; x <= right + 1; ++x) {
    // Trees come down for it, but not where someone has put something
    for (auto y = corner.y - 1; y <= footIn(x).y; ++y) {
      const auto there = world.front(x, y);
      if (there != Tile::trunk && there != Tile::sapling && !vacant({x, y})) return std::nullopt;
    }
  }
  return corner;
}

Job Sim::floorOf(const Tower& tower, std::int32_t floor, const Care& care) {
  const auto [wide, tall] = care.size;

  const Point corner{tower.corner.x, tower.corner.y - floor * riseOf(care.size)};
  const auto foot = corner.y + tall - 1;
  const bool toRight = tower.stairwell > corner.x;
  Job part{.kind = floor == 0 ? care.ground : care.goal,
           .at = corner,
           .material = care.material,
           .corner = corner,
           .size = care.size};
  const Opening left{Tile::door, {corner.x - 1, foot}}, right{Tile::door, {corner.x + wide, foot}};
  // The ground floor is a way through, and its first door is the one on the outside. The others have only
  // the stairwell to go to.
  if (floor == 0) part.openings.push_back(toRight ? left : right);
  part.openings.push_back(toRight ? right : left);
  const auto hatch = toRight ? corner.x : corner.x + wide - 1;
  if (floor > 0) part.openings.push_back({Tile::hatch, {hatch, corner.y + tall}});
  part.openings.push_back({Tile::hatch, {hatch, corner.y - 1}});
  return part;
}

Job Sim::stairsBy(const Tower& tower, std::int32_t floor, const Care& care) {
  const Point corner{tower.stairwell, tower.corner.y - floor * riseOf(care.size)};
  Job part{.kind = care.between,
           .at = corner,
           .material = Tile::ladder,
           .corner = corner,
           .size = {1, care.size.tall}};
  if (floor > 0) part.openings.push_back({Tile::ladder, {corner.x, corner.y + care.size.tall}});
  part.openings.push_back({Tile::ladder, {corner.x, corner.y - 1}});
  return part;
}

const Shared* Sim::known(const Job& part) const {
  for (const auto which : goalsAt(part.corner)) {
    if (shared[which].goal.isSame(part)) return &shared[which];
  }
  return nullptr;
}

bool Sim::isBuiltUp(Point at) const {
  constexpr auto most = std::ranges::max(roles::builder, {}, [](const Care& care) { return care.size.wide; });
  constexpr auto half = pairOf(most.size) / 2 + 1; // with its outer wall
  return std::ranges::any_of(goalsNear({at.x - half, at.y - 1}, {at.x + half, at.y + 1}), [&](auto which) {
    const auto& goal = shared[which].goal;
    return goal.kind == Job::Kind::stairs && std::abs(goal.corner.x - at.x) <= half;
  });
}

std::vector<Sim::Tower> Sim::pairAt(std::int32_t away, bool right, const Care& care,
                                    std::span<const Tower> others, std::span<const Job> busy) {
  const auto wide = care.size.wide;
  const Size both{pairOf(care.size), care.size.tall};
  const auto left = right ? home.x + away : home.x - away - both.wide + 1;
  const auto stairwell = left + wide + 1;
  const auto pair = [&](std::int32_t top) {
    const auto further = away + wide + 3;
    return std::vector<Tower>{
        {.corner = {left, top}, .stairwell = stairwell, .away = right ? away : further},
        {.corner = {stairwell + 2, top}, .stairwell = stairwell, .away = right ? further : away}};
  };
  // The ground may have been dug or built up since it was started
  const auto level = surface(world.from(), stairwell);
  for (const auto which : goalsNear({stairwell, level - groundMoves}, {stairwell, level + groundMoves})) {
    const auto& goal = shared[which].goal;
    // The lowest has nothing to go on down to
    if (goal.kind == care.between && goal.corner.x == stairwell && goal.openings.size() == 1)
      return pair(goal.corner.y);
  }
  const auto corner = cornerAt(left, both);
  if (!corner) return {};
  const auto crowded = [&](const Job& goal) { return crowds(goal, *corner, both, both.wide); };
  if (std::ranges::any_of(others, [&](const Tower& tower) { return crowded(stairsBy(tower, 0, care)); }) ||
      std::ranges::any_of(busy, crowded))
    return {};
  const auto margin = apart + both.wide;
  const auto near = goalsNear({corner->x - margin, corner->y - 2},
                              {corner->x + both.wide + margin, corner->y + both.tall + 2});
  if (std::ranges::any_of(near, [&](auto each) { return crowded(shared[each].goal); })) return {};
  return pair(corner->y);
}

std::vector<Job> Sim::growth(const Care& care, std::uint32_t missing) {
  const auto most = std::min(missing, furthestAhead);
  const auto climb = [&](std::int32_t floor) {
    return floor * riseOf(care.size) * static_cast<std::int32_t>(climbing) / 100;
  };
  const auto busy = underway(); // of which some may not be the society's any more
  std::vector<Tower> towers;
  std::uint32_t planned = 0;
  // Whatever is quickest to get to first, whether that's up or along
  for (auto steps = clearOfChest; steps <= furthestSite; ++steps) {
    if (const auto away = steps - climb(1); away >= clearOfChest) {
      for (const bool right : {true, false}) {
        const auto pair = pairAt(away, right, care, towers, busy);
        towers.insert(towers.end(), pair.begin(), pair.end());
      }
    }
    for (auto& tower : towers) {
      for (; !tower.full && tower.away + climb(tower.floor) <= steps; ++tower.floor) {
        const auto part = floorOf(tower, tower.floor, care);
        const auto under = floorOf(tower, tower.floor - 1, care);
        const auto* there = known(part);
        const auto* below = known(under);
        // What someone gave up on is left alone for a while, and so is what would go on it
        const auto left = [this](const Shared* each) {
          return each != nullptr && !each->done() && ticks < each->from;
        };
        const auto inTheWay = [this](const Job& each) {
          return std::ranges::any_of(goalsNear(each),
                                     [&](auto which) { return shared[which].goal.clashes(each); });
        };
        tower.full = left(there) || left(below) || inTheWay(part) || (below == nullptr && inTheWay(under));
        if (tower.full || there != nullptr) continue; // so it's counted already
        std::vector<Job> parts;
        if (below == nullptr && tower.floor == 1) {
          parts.push_back(under);
        } else if (below != nullptr && below->done() && !below->broken) {
          parts.push_back(part);
        }
        if (!parts.empty()) {
          // And the stairwell up to there, as far as there's none yet
          for (auto floor = 0; floor <= (below == nullptr ? 0 : tower.floor); ++floor) {
            const auto stairs = stairsBy(tower, floor, care);
            if (known(stairs) == nullptr) parts.push_back(stairs);
          }
          return parts;
        }
        if (++planned >= most) return {};
      }
    }
  }
  return {};
}

std::optional<Job> Sim::unfinished(const Person& person) {
  std::vector<std::pair<std::uint32_t, const Job*>> found;
  for (const auto which : unmet) {
    const auto& each = shared[which];
    if (ticks < each.from || !seesTo(person.role, each.goal.kind)) continue;
    if (const auto* below = partBefore(each.goal); below != nullptr && !below->done()) continue;
    found.emplace_back(stepsLeft(person.at, wayIn(each.goal)), &each.goal);
  }
  std::ranges::stable_sort(found, std::ranges::less{}, [](const auto& each) { return each.first; });
  if (found.empty()) return std::nullopt;
  std::map<std::pair<std::int32_t, std::int32_t>, std::vector<const Job*>> crews; // by the goal's corner
  for (const auto number : building) {
    for (const auto& job : people[number - 1].jobs) {
      if (job.isUnderway()) crews[{job.corner.x, job.corner.y}].push_back(&job);
    }
  }
  for (const auto& [away, goal] : found) {
    const auto there = crews.find({goal->corner.x, goal->corner.y});
    const auto crew = there == crews.end() ? 0 : std::ranges::count_if(there->second, [goal](const Job* job) {
      return job->isSame(*goal);
    });
    const auto missed = missedBy(*goal);
    const auto room = static_cast<std::uint32_t>(goal->size.wide * goal->size.tall / roomToShare);
    if (!missed.waits && std::cmp_less_equal(crew, std::min(room, missed.count / enoughToShare)))
      return *goal;
  }
  return std::nullopt;
}

void Sim::takeOn(Person& person, std::uint32_t number) {
  if (person.gaveUp.tick != 0 && ticks < person.gaveUp.tick + afterGivingUp) return;
  if (const auto goal = unfinished(person)) {
    pursue(person, number, *goal);
    return;
  }
  // What's needed most first, and of those that are as bad, the first in the list
  std::vector<std::pair<std::uint64_t, const Care*>> wanted;
  for (const auto& care : caresOf(person.role)) {
    if (const auto much = std::uint64_t{shortOf(care)} * care.counts; much > 0)
      wanted.emplace_back(much, &care);
  }
  std::ranges::stable_sort(wanted, std::ranges::greater{}, [](const auto& each) { return each.first; });
  for (const auto& [much, care] : wanted) {
    const auto parts = care->what == Care::What::ores ? mining(person) : growth(*care, missingOf(*care));
    for (const auto& part : parts) {
      if (part.isGoal()) {
        pursue(person, number, part);
      } else {
        person.jobs.push_back(part);
        note(part, number);
      }
    }
    if (!parts.empty()) return;
  }
}

void Sim::pursue(Person& person, std::uint32_t number, Job goal) {
  goal.left = UINT32_MAX;
  const auto near = goalsNear(goal);
  if (std::ranges::none_of(near, [&](auto each) { return shared[each].goal.isSame(goal); })) {
    if (std::ranges::any_of(near, [&](auto each) { return shared[each].goal.clashes(goal); })) {
      std::erase_if(shared, [&goal](const Shared& each) { return each.goal.clashes(goal); });
      listAll();
    }
    share({.goal = goal});
  }
  person.jobs.push_back(goal);
  building.insert(number);
}

void Sim::beIdle(Person& person, std::uint32_t number) {
  if ((ticks + number) % ticksPerSecond != 0) return;
  attend(person, number, When::idle);
  if (person.jobs.empty()) takeOn(person, number);
  if (!person.jobs.empty()) person.posted = false;
}

}
