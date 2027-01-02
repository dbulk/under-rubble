// How people choose what to do by themselves, which goes only by the lists in roles.hpp. They go by what is
// around them and what is in the chest, and never go through everyone. What others are seeing to already
// counts as done, so they don't all run at the same thing.
#include "roles.hpp"

#include "crops.hpp"
#include "generate.hpp"
#include "goals.hpp"
#include "random.hpp"
#include "sim.hpp"
#include "trees.hpp"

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

constexpr std::uint32_t afterGivingUp = 60 * ticksPerSecond; // ticks, before they take on something else
constexpr std::uint32_t enoughToShare = 14; // things missing from a goal, for each one more to join in
constexpr std::int32_t roomToShare =
    24; // tiles inside it, for each one more, or they'd be in each other's way
constexpr std::int32_t clearOfChest = 6;  // columns, so that people can get to it
constexpr std::int32_t apart = 4;         // columns between two towers at least, to get past
constexpr std::int32_t furthestApart = 8; // and that one may keep free at most
// What a builder counts in steps, next to walking there, to choose what to do next. Together they say how
// tall and how close together a town gets.
constexpr std::int32_t elbowRoom = 12;    // for each one who's on it already
constexpr std::int32_t anotherFloor = 12; // to start one, and not finish or mend what there is
constexpr std::int32_t startingNew = 30;  // to start another tower, and not carry on with one
constexpr std::int32_t apartFromTown =
    2; // for each column from there to the nearest tower, or they'd scatter
constexpr std::uint32_t enoughForOne = 6;  // things missing for each of those on it, or they'd only wait
constexpr std::int32_t highestTown = 128;  // rows over the ground that they look for what's begun
constexpr std::int32_t deepestCellar = 32; // and under it
// What farmers go by to tell which there's less of in the chest, food or wood, in meals of fruit. First
// guesses, to be tuned.
constexpr std::uint64_t mealsInGrain = 2; // as nobody is hungry again for twice as long
constexpr std::uint64_t mealsInWood = 1;
constexpr std::int32_t apartFromFields = 2; // steps, for each column from a new field to the nearest
constexpr std::int32_t roomForTree =
    6; // columns from one planted by a farmer to the next, or it would be a grove
constexpr std::size_t treesAtOnce = 4; // for a farmer to plant on one trip
constexpr std::int32_t climbing = 6;   // steps, for each row up to a floor
// How many floors a tower gets at most, with the one on the ground, which differs from one to the next. Dave
// chose these, and that most are about halfway between them.
constexpr std::int32_t fewestFloors = 5;
constexpr std::int32_t mostFloors = 12;
constexpr std::int32_t outside = 2; // columns of level ground past the inside of a tower: a wall and a step
constexpr std::int32_t mostUneven = 8; // rows that the ground for a tower or a field may rise or fall
constexpr std::int32_t leveling = 1;   // steps, for each tile it takes to make that level

/** What a tower is like: how big each floor is inside, what it's made of, how many columns it keeps free
 * beside it, and which side its ladders are on. Nothing keeps it, as it goes only by the seed and the column
 * it starts in. */
struct Like {
  Size size;
  Tile material;
  std::int32_t apart;
  bool hatchRight;
  std::int32_t floors;
};

Like likeAt(std::uint64_t seed, std::int32_t left, const Care& care) {
  const auto pick = [&](std::int32_t which, std::int32_t least, std::int32_t most) {
    return least + below(roll(seed, Purpose::towers, left, which), most - least + 1);
  };
  return {.size = {pick(0, care.smallest.wide, care.largest.wide),
                   pick(2, care.smallest.tall, care.largest.tall)},
          .material = care.materials.at(
              static_cast<std::size_t>(pick(3, 0, static_cast<std::int32_t>(care.materials.size()) - 1))),
          .apart = pick(5, apart, furthestApart),
          .hatchRight = pick(1, 0, 1) == 1,
          // Three dice come to close to a normal distribution, in whole numbers and with an end to both sides
          .floors = fewestFloors + pick(6, 0, 2) + pick(7, 0, 2) + pick(8, 0, mostFloors - fewestFloors - 4)};
}

/** Whether something would be in the way of what's to go in a size, with room to get past. A field needs
 * none, but for a step outside a door, so it can go between two towers. */
bool crowds(const Job& goal, Point corner, Size size, std::uint64_t seed, const Care& care,
            bool field = false) {
  // A mine only has to stay out from under their walls
  if (goal.isWay())
    return corner.x - 1 < goal.corner.x + goal.size.wide && goal.corner.x < corner.x + size.wide + 1 &&
           goal.corner.y <= corner.y + size.tall + 1;
  auto left = goal.corner.x, right = left + goal.size.wide - 1, free = apart;
  // A field is no wall to get past, and the town goes around it, which Dave chose. It's level with a step
  // outside the door, which that needs.
  if (goal.isField()) free = 1;
  if (goal.isSite()) {
    left += outside;
    right -= outside;
  }
  if (goal.isSite() || goal.kind == care.ground) free = likeAt(seed, left, care).apart;
  if (field) free = 0;
  // They may stand on ground of another height
  return corner.x - 1 - free <= right + 1 && left - 1 <= corner.x + size.wide + free &&
         std::abs(goal.corner.y - corner.y) <= deepestCellar;
}

/** How many tiles of its material a floor takes at most: the walls behind it, and all around */
constexpr std::uint32_t takes(const Job& part) {
  const auto [wide, tall] = part.size;
  return static_cast<std::uint32_t>((wide * tall) + (2 * (wide + 2)) + (2 * tall));
}
/** Rows from one floor to the next */
constexpr std::int32_t riseOf(Size floor) { return floor.tall + 1; }

}

std::vector<Job> Sim::underway() {
  std::vector<Job> found;
  std::erase_if(builders, [&](std::uint32_t number) {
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

std::uint64_t Sim::stockFor(const Care& care) const {
  switch (care.what) {
  case Care::What::beds:           // a builder builds, whether anyone needs it or not, which Dave chose
  case Care::What::ores: return 0; // there's never enough
  case Care::What::food:
    return (std::uint64_t{hoard.count(Tile::grain)} * mealsInGrain) + hoard.count(Tile::fruit);
  case Care::What::trees: return std::uint64_t{hoard.count(Tile::trunk)} * mealsInWood;
  }
  return 0;
}

std::optional<std::pair<Point, std::int32_t>> Sim::siteAt(std::int32_t left, Size size, std::int32_t beside) {
  std::vector<std::int32_t> feet;
  for (auto x = left - beside; x < left + size.wide + beside; ++x) {
    const auto foot = footIn(x);
    if (!canDig({x, foot.y + 1})) return std::nullopt;
    const auto there = world.front(x, foot.y);
    const bool wild = there == Tile::grain && world.changedBy(x, foot.y) == 0;
    if (there != Tile::trunk && there != Tile::sapling && !wild && !vacant(foot)) return std::nullopt;
    feet.push_back(foot.y);
  }
  std::ranges::sort(feet);
  if (feet.back() - feet.front() > mostUneven) return std::nullopt;
  // What's dug off the high side fills up the low one
  const auto middle = feet[feet.size() / 2];
  std::int32_t work = 0;
  for (const auto foot : feet) work += std::abs(foot - middle);
  return std::pair(Point{left, middle - size.tall + 1}, work);
}

Job Sim::floorOf(const Tower& tower, std::int32_t floor, const Care& care) {
  const auto [wide, tall] = tower.size;
  const Point corner{tower.corner.x, tower.corner.y - floor * riseOf(tower.size)};
  const auto foot = corner.y + tall - 1;
  Job part{.kind = floor == 0 ? care.ground : care.goal,
           .at = corner,
           .material = tower.material,
           .corner = corner,
           .size = tower.size};
  const auto hatch = tower.hatchRight ? corner.x + wide - 1 : corner.x;
  // The ground floor is a way through, and the rest are reached by the ladders inside
  if (floor == 0) {
    part.openings.push_back({Tile::door, {corner.x - 1, foot}});
    part.openings.push_back({Tile::door, {corner.x + wide, foot}});
  } else {
    part.openings.push_back({Tile::hatch, {hatch, corner.y + tall}});
  }
  part.openings.push_back({Tile::hatch, {hatch, corner.y - 1}});
  return part;
}

Job Sim::groundOf(const Tower& tower) {
  const Point corner{tower.corner.x - outside, tower.corner.y + tower.size.tall - 1};
  return {.kind = Job::Kind::level,
          .at = corner,
          .material = Tile::stone,
          .corner = corner,
          .size = {tower.size.wide + (2 * outside), 1}};
}

const Shared* Sim::known(const Job& part) const {
  for (const auto which : goalsAt(part.corner)) {
    if (shared[which].goal.isSame(part)) return &shared[which];
  }
  return nullptr;
}

bool Sim::isBuiltUp(Point at) const {
  const auto most = roles::builder.front().largest.wide + outside;
  return std::ranges::any_of(
      goalsNear({at.x - most, at.y - deepestCellar}, {at.x + most, at.y + deepestCellar}), [&](auto which) {
        const auto& goal = shared[which].goal;
        const auto more = goal.isSite() ? 0 : outside;
        return (goal.isSite() || goal.isRoom()) && at.x >= goal.corner.x - more &&
               at.x < goal.corner.x + goal.size.wide + more;
      });
}

Tile Sim::materialFor(const Job& part, const Care& care) const {
  const auto what = part.material;
  if (!core::kind(what).rock) return what;
  if (std::abs(part.corner.x - home.x) > lookAround) return care.materials.front(); // it's too far to carry
  std::uint64_t needed = takes(part);
  const auto [x, y] = part.corner;
  for (const auto which : goalsNear({x - lookAround, y - highestTown}, {x + lookAround, y + highestTown})) {
    const auto& [goal, broken, from] = shared[which];
    if (goal.left != 0 && goal.material == what && !goal.isWay()) needed += takes(goal);
  }
  return hoard.count(what) >= needed ? what : care.materials.front();
}

std::optional<Sim::Tower> Sim::towerAt(std::int32_t left, const Care& care) {
  const auto like = likeAt(world.from(), left, care);
  Tower tower{.corner = {left, 0},
              .size = like.size,
              .material = like.material,
              .hatchRight = like.hatchRight,
              .floors = like.floors};
  const auto level = surface(world.from(), left);
  for (const auto which : goalsNear({left - outside, level - deepestCellar}, {left, level + deepestCellar})) {
    const auto& goal = shared[which].goal;
    if (goal.kind == care.ground && goal.corner.x == left && goal.size == like.size) {
      tower.corner = goal.corner;
      return tower;
    }
    if (goal.isSite() && goal.corner.x == left - outside) {
      tower.corner.y = goal.corner.y - like.size.tall + 1;
      return tower;
    }
  }
  const auto site = siteAt(left, like.size, outside);
  if (!site) return std::nullopt;
  tower.corner = site->first;
  tower.work = site->second;
  // As far as the widest that could be too near
  const auto margin = furthestApart + care.largest.wide + 4;
  const auto near =
      goalsNear({left - margin, tower.corner.y - deepestCellar},
                {left + like.size.wide + margin, tower.corner.y + like.size.tall + deepestCellar});
  // Each keeps its own columns free, and the next has to be far enough for both
  if (std::ranges::any_of(near, [&](auto each) {
        return crowds(shared[each].goal, tower.corner, like.size, world.from(), care);
      }))
    return std::nullopt;
  return tower;
}

std::uint32_t Sim::handsOn(const Job& goal) {
  const auto found = hands.find({goal.corner.x, goal.corner.y, goal.kind});
  if (found == hands.end()) return 0;
  std::erase_if(found->second, [&](std::uint32_t number) {
    return std::ranges::none_of(people[number - 1].jobs,
                                [&](const Job& job) { return job.isUnderway() && job.isSame(goal); });
  });
  const auto count = static_cast<std::uint32_t>(found->second.size());
  if (count == 0) hands.erase(found);
  return count;
}

std::vector<Job> Sim::nextFloor(const Tower& tower, const Care& care) {
  for (std::int32_t floor = 0; floor < tower.floors; ++floor) {
    auto part = floorOf(tower, floor, care);
    if (const auto* there = known(part); there != nullptr) {
      if (!there->done() || there->broken) return {}; // nothing goes on it yet
      continue;
    }
    if (floor == 0) {
      // The ground first, which claims it. The ground floor then takes its place.
      auto ground = groundOf(tower);
      const auto* claimed = known(ground);
      if (claimed == nullptr) {
        ground.material = materialFor(ground, care);
        return {ground};
      }
      if (!claimed->done() || claimed->broken) return {};
    }
    if (std::ranges::any_of(goalsNear(part), [&](auto which) {
          const auto& goal = shared[which].goal;
          return !goal.isSite() && goal.clashes(part);
        }))
      return {};
    part.material = materialFor(part, care);
    return {part};
  }
  return {}; // it's as tall as it gets
}

std::vector<Job> Sim::building(const Person& person, const Care& care) {
  const auto from = person.at.x;
  const auto level = surface(world.from(), from);
  std::vector<std::pair<std::int32_t, const Job*>> begun;
  std::vector<std::int32_t> towers; // the left of each
  bool stuck = false;
  for (const auto which :
       goalsNear({from - lookAround, level - highestTown}, {from + lookAround, level + deepestCellar})) {
    const auto& each = shared[which];
    if (!seesTo(person.role, each.goal.kind) || std::abs(each.goal.corner.x - from) > lookAround) continue;
    if (each.goal.isSite()) towers.push_back(each.goal.corner.x + outside);
    if (each.goal.kind == care.ground &&
        each.goal.size == likeAt(world.from(), each.goal.corner.x, care).size)
      towers.push_back(each.goal.corner.x);
    if (each.done() && !each.broken) continue;
    if (ticks < each.from) {
      stuck = true; // as someone gave up on it
      continue;
    }
    if (const auto* below = partBefore(each.goal); below != nullptr && !below->done()) continue;
    const auto door = wayIn(each.goal);
    const auto steps = std::abs(door.x - from) + (climbing * std::abs(door.y - each.goal.corner.y));
    begun.emplace_back(steps + (elbowRoom * static_cast<std::int32_t>(handsOn(each.goal))), &each.goal);
  }

  // Lending a hand with what's begun
  auto least = INT32_MAX;
  std::vector<Job> best;
  std::ranges::stable_sort(begun, std::ranges::less{}, [](const auto& each) { return each.first; });
  for (const auto& [steps, goal] : begun) {
    const auto missed = missedBy(*goal);
    // With nobody on it, someone goes even if others have mended it since, as they're who sees that it's done
    const auto crew = handsOn(*goal);
    if (missed.waits || (crew > 0 && missed.count <= crew * enoughForOne)) continue;
    least = steps;
    best = {*goal};
    break;
  }

  // Or another floor on what stands
  for (const auto left : towers) {
    const auto tower = towerAt(left, care);
    if (!tower) continue;
    auto parts = nextFloor(*tower, care);
    if (parts.empty()) continue;
    const auto up = std::max(tower->corner.y - parts.front().corner.y, 0);
    const auto steps = std::abs(left - from) + (climbing * up) + anotherFloor;
    if (steps >= least) continue;
    least = steps;
    best = std::move(parts);
  }

  // Or something new, beside what there is. Not while something near by is stuck, or they'd leave one after
  // another behind them.
  if (stuck) return best;
  for (auto away = 0; away <= lookAround && away + startingNew < least; ++away) {
    for (const auto left : {from + away, from - away}) {
      auto beside = towers.empty() ? 0 : 2 * lookAround;
      for (const auto each : towers) beside = std::min(beside, std::abs(each - left));
      const auto steps = away + startingNew + (apartFromTown * beside);
      if (steps >= least || (beside == 0 && !towers.empty())) continue;
      const auto tower = towerAt(left, care);
      if (!tower || steps + (leveling * tower->work) >= least) continue;
      auto parts = nextFloor(*tower, care);
      if (parts.empty()) continue;
      least = steps + (leveling * tower->work);
      best = std::move(parts);
    }
  }
  return best;
}

bool Sim::isFieldCrowded(const Job& field) const {
  return std::ranges::any_of(roles::builder, [&](const Care& care) {
    // As far as the widest that could be too near
    const auto margin = furthestApart + care.largest.wide + 4;
    const auto [x, y] = field.corner;
    const auto near =
        goalsNear({x - margin, y - deepestCellar}, {x + field.size.wide + margin, y + deepestCellar});
    return std::ranges::any_of(near, [&](auto which) {
      const auto& goal = shared[which].goal;
      return goal.clashes(field) ||
             (!goal.isField() && crowds(goal, field.corner, field.size, world.from(), care, true));
    });
  });
}

bool Sim::hasSeedToSpare(const Person& person) {
  // What's for the fields that are still to be planted isn't to spare
  std::uint64_t spoken = 0;
  bool any = false;
  const auto [x, y] = person.at;
  for (const auto which : goalsNear({x - lookAround, y - lookAround}, {x + lookAround, y + lookAround})) {
    const auto& each = shared[which];
    if (!each.goal.isField()) continue;
    any = true;
    // Until it's level, what's to be dug and filled is missing too, and takes no seed
    if (!each.done())
      spoken += std::min(missedBy(each.goal).count, static_cast<std::uint32_t>(each.goal.size.wide));
  }
  const auto number = static_cast<std::uint32_t>(&person - people.data()) + 1;
  std::uint64_t seed = std::uint64_t{person.carried.count(Tile::grain)} + hoard.count(Tile::grain);
  if (seed <= spoken &&
      (nearestLying(person.at, seesGrain, Tile::grain, number) || nearestWild(person.at, lookAround)))
    seed += wildWide;
  return seed > spoken || !any; // for the first, they go as far as it takes
}

std::vector<Job> Sim::newField(const Person& person, const Care& care) {
  if (!hasSeedToSpare(person)) return {};
  const auto from = person.at.x;
  std::vector<std::pair<std::int32_t, std::int32_t>> fields; // the first and last column of each
  for (const auto which : goalsNear({from - lookAround, person.at.y - lookAround},
                                    {from + lookAround, person.at.y + lookAround})) {
    const auto& goal = shared[which].goal;
    if (goal.isField()) fields.emplace_back(goal.corner.x, goal.corner.x + goal.size.wide - 1);
  }
  auto least = INT32_MAX;
  std::vector<Job> best;
  for (auto away = 0; away <= lookAround && away < least; ++away) {
    for (const bool right : {true, false}) {
      const auto near = right ? from + away : from - away;
      const auto more = care.largest.wide - care.smallest.wide + 1;
      // As wide as it's meant to be, or if there's no room for that, such as between two towers, as wide as
      // there is
      auto wide = care.smallest.wide + below(roll(world.from(), Purpose::fields, near, 0), more);
      for (; wide >= care.smallest.wide; --wide) {
        const auto left = right ? near : near - wide + 1;
        if (left - clearOfChest < home.x && home.x < left + wide - 1 + clearOfChest) continue;
        auto beside = fields.empty() ? 0 : 2 * lookAround;
        for (const auto& [first, last] : fields)
          beside = std::min(beside, std::max({first - (left + wide - 1), left - last, 0}));
        const auto steps = away + (apartFromFields * beside);
        if (steps >= least) continue;
        const auto site = siteAt(left, {wide, 1}, 0);
        if (!site) continue;
        const auto& [corner, uneven] = *site;
        auto work = uneven;
        for (auto x = left; x < left + wide; ++x) {
          // Under what's dug off there may be rock, which has to make way for earth
          const Point under{x, corner.y + 1};
          if (blocked(world, under) && world.front(x, under.y) != Tile::earth) work += 2;
        }
        // What's left standing beside it is a wall to climb
        for (const auto x : {left - 1, left + wide})
          work += climbing * std::max(std::abs(footIn(x).y - corner.y) - 1, 0);
        const auto trouble = steps + (leveling * work);
        if (trouble >= least) continue;
        const Job field{.kind = care.goal,
                        .at = corner,
                        .material = care.materials.front(),
                        .corner = corner,
                        .size = {wide, 1}};
        if (isFieldCrowded(field)) continue;
        least = trouble;
        best = {field};
        break;
      }
    }
  }
  return best;
}

std::vector<Point> Sim::treesComing() {
  std::vector<Point> found;
  std::erase_if(planters, [&](std::uint32_t number) {
    const auto before = found.size();
    for (const auto& job : people[number - 1].jobs) {
      if (job.plantsTree()) found.push_back(job.at);
    }
    return found.size() == before;
  });
  return found;
}

std::vector<std::int32_t> Sim::treesAround(std::int32_t middle) {
  std::vector<std::int32_t> found;
  const auto furthest = farthestTree + roomForTree;
  for (const auto at : treesComing()) {
    if (std::abs(at.x - middle) <= furthest) found.push_back(at.x);
  }
  for (auto x = middle - furthest; x <= middle + furthest; ++x) {
    const auto foot = footIn(x);
    const auto there = world.front(x, foot.y);
    if (there == Tile::trunk || there == Tile::sapling) found.push_back(x);
  }
  return found;
}

std::vector<Job> Sim::newTrees(const Person& person) {
  const auto middle = person.at.x;
  auto trees = treesAround(middle);
  // Fruit first, as with none there's nothing to plant
  const std::size_t has = person.carried.count(Tile::fruit);
  auto fruit = has;
  std::vector<Job> jobs;
  if (has == 0) {
    Job get{.kind = Job::Kind::fetch, .at = home, .material = Tile::fruit};
    fruit = static_cast<std::size_t>(std::min<std::uint64_t>(hoard.count(Tile::fruit), treesAtOnce));
    if (fruit == 0) {
      const auto number = static_cast<std::uint32_t>(&person - people.data()) + 1;
      const auto from = person.at;
      std::optional<Point> nearest;
      for (const auto at : lyingInSight(person, number, Tile::fruit)) {
        if (othersAt(at, number) >= world.lying(at.x, at.y, Tile::fruit) || !stands(world, at)) continue;
        if (!nearest || stepsLeft(from, at) < stepsLeft(from, *nearest)) nearest = at;
      }
      if (!nearest) return {};
      get = {.kind = Job::Kind::pick, .at = *nearest, .material = Tile::fruit};
      fruit = world.lying(nearest->x, nearest->y, Tile::fruit) - othersAt(*nearest, number);
    }
    fruit = std::min(fruit, treesAtOnce);
    if (!person.carried.hasRoom(Tile::fruit)) return {{.kind = Job::Kind::unload, .at = home}};
    get.left = static_cast<std::uint32_t>(fruit);
    jobs.push_back(get);
  }
  const auto most = jobs.size() + std::min(fruit, treesAtOnce);
  for (auto away = 0; away <= farthestTree && jobs.size() < most; ++away) {
    for (const auto x : {middle + away, middle - away}) {
      if (jobs.size() == most) break;
      if (std::abs(x - home.x) < clearOfChest) continue;
      if (std::ranges::any_of(trees, [&](std::int32_t each) { return std::abs(each - x) < roomForTree; }))
        continue;
      const auto foot = footIn(x);
      if (!hasSpot(Tile::fruit, foot)) continue;
      jobs.push_back({.kind = Job::Kind::place, .at = foot, .material = Tile::fruit});
      trees.push_back(x);
    }
  }
  if (jobs.empty() || !jobs.back().plantsTree()) return {}; // there's no room for any
  return jobs;
}

std::vector<Job> Sim::startFor(const Person& person, const Care& care) {
  switch (care.what) {
  case Care::What::beds: return building(person, care);
  case Care::What::ores: return mining(person);
  case Care::What::food: return newField(person, care);
  case Care::What::trees: return newTrees(person);
  }
  return {};
}

std::optional<Job> Sim::unfinished(const Person& person) {
  if (person.role == Role::builder) return std::nullopt; // who see to that as they choose, in building()
  // Ripe fields come before those that are still to be planted, as the seed for them comes from there
  std::vector<std::pair<std::pair<bool, std::uint32_t>, const Job*>> found;
  const auto [x, y] = person.at;
  for (const auto which : goalsNear({x - lookAround, y - lookAround}, {x + lookAround, y + lookAround})) {
    const auto& each = shared[which];
    if ((each.done() && !each.broken) || ticks < each.from || !seesTo(person.role, each.goal.kind)) continue;
    if (const auto* below = partBefore(each.goal); below != nullptr && !below->done()) continue;
    found.emplace_back(std::pair(each.goal.isField() && !each.broken, stepsLeft(person.at, wayIn(each.goal))),
                       &each.goal);
  }
  std::ranges::stable_sort(found, std::ranges::less{}, [](const auto& each) { return each.first; });
  for (const auto& [away, goal] : found) {
    const auto missed = missedBy(*goal);
    const auto room = static_cast<std::uint32_t>(goal->size.wide * goal->size.tall / roomToShare);
    if (!missed.waits && handsOn(*goal) <= std::min(room, missed.count / enoughToShare)) return *goal;
  }
  return std::nullopt;
}

void Sim::takeOn(Person& person, std::uint32_t number) {
  if (person.gaveUp.tick != 0 && ticks < person.gaveUp.tick + afterGivingUp) return;
  if (const auto goal = unfinished(person)) {
    pursue(person, number, *goal);
    return;
  }
  // Whatever the chest has the least for first, and of those that are as bad, the first in the list
  std::vector<std::pair<std::uint64_t, const Care*>> wanted;
  for (const auto& care : caresOf(person.role)) wanted.emplace_back(stockFor(care), &care);
  std::ranges::stable_sort(wanted, std::ranges::less{}, [](const auto& each) { return each.first; });
  for (const auto& [stock, care] : wanted) {
    const auto parts = startFor(person, *care);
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
    if (std::ranges::any_of(near, [&](auto each) { return shared[each].goal.clashes(goal); }))
      makeWayFor(goal);
    share({.goal = goal});
  }
  person.jobs.push_back(goal);
  builders.insert(number);
  auto& on = hands[{goal.corner.x, goal.corner.y, goal.kind}];
  if (!std::ranges::contains(on, number)) on.push_back(number);
}

void Sim::beIdle(Person& person, std::uint32_t number) {
  if ((ticks + number) % ticksPerSecond != 0) return;
  attend(person, number, When::idle);
  if (person.jobs.empty()) takeOn(person, number);
  if (!person.jobs.empty()) person.posted = false;
}

}
