// How people see to their own needs, which goes only by the list in needs.hpp. When one presses they choose a
// way to meet it, once, and put off what they're doing for a job like any other. Ways are weighed in time:
// how much of the need goes for each tick that it takes, with getting there and back. So a bed close by is
// better than the ground, and one that's very far away isn't. A need that can't be met just anywhere, as
// there has to be food for hunger, has them go and look for a way when they see none. One that kills has them
// set off before it presses, if they're so far from any way to it that they'd be too late.
#include "needs.hpp"

#include "generate.hpp"
#include "random.hpp"
#include "sim.hpp"
#include "trees.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <queue>
#include <tuple>
#include <utility>
#include <vector>

namespace core {

namespace {

constexpr std::uint64_t worthOfOne = 1000; // what a way is worth that eases a need by 1 a tick, all told
constexpr std::uint32_t stretch = ticksPerSecond; // ticks, before they notice that the bed is gone, say
constexpr std::uint32_t slotsToDig = 2;           // which they leave empty when they take food along
constexpr std::uint32_t packingReach = 32; // steps to go for something to take along, from one to the next
// How long someone allows to get to food, which is well over what it mostly takes. Up is slow, as they often
// have to dig or build the way, slower the hungrier they are.
constexpr std::uint64_t ticksUp = 200;     // for each row
constexpr std::uint64_t ticksAlong = 10;   // for each column
constexpr std::int32_t columnsToLook = 64; // from where they come up, if there's none in the chest
constexpr std::int32_t rowsAround =
    lookAround / 2; // to look for a bed in, as a row up is as far as two along
constexpr std::uint32_t beforeLooking = 30 * ticksPerSecond; // ticks, once there was no way to any

/** How many of a thing people like to have on them for their needs, if they can */
std::uint32_t packsOf(Tile what) {
  std::uint32_t most = 0;
  for (const auto& need : needs) {
    for (const auto& way : need.ways) most = std::max(most, way.thing == what ? way.packs : 0);
  }
  return most;
}

}

Levels Sim::arriving(std::uint32_t number) const {
  // Not all in step, or everyone who came together would want a bed at the same moment
  Levels levels;
  for (std::size_t i = 0; i < needs.size(); ++i) {
    const auto rolled =
        roll(world.from(), Purpose::needs, static_cast<std::int32_t>(number), static_cast<std::int32_t>(i));
    const auto most = static_cast<std::int32_t>(needs.at(i).presses / 2);
    levels.set(static_cast<Need>(i), static_cast<std::uint32_t>(below(rolled, most)), ticks);
  }
  return levels;
}

bool Sim::mustLeave(const Person& person, Need need) {
  const auto& what = kind(need);
  if (what.kills == 0) return false;
  const auto level = person.levels.of(need, ticks);
  const std::uint64_t left = what.kills - std::min(level, what.kills);
  const auto allows = [&](std::int64_t down, std::int64_t across) {
    return static_cast<std::uint64_t>(std::max<std::int64_t>(down, 0)) * ticksUp +
           static_cast<std::uint64_t>(std::abs(across)) * ticksAlong;
  };
  // It's for whoever is far down, so most people are done here
  auto needed = allows(std::int64_t{person.at.y} - surface(world.from(), person.at.x), columnsToLook);
  const auto stored = [&](const Way& way) {
    return way.where == Way::Where::chest && hoard.count(way.thing) > 0;
  };
  if (std::ranges::any_of(what.ways, stored))
    needed = std::min(needed, allows(std::int64_t{person.at.y} - home.y, std::int64_t{person.at.x} - home.x));
  if (left > needed) return false;
  return std::ranges::none_of(what.ways, [&](const Way& way) {
    if (way.where == Way::Where::carried) return person.carried.has(way.thing);
    return way.where == Way::Where::lying && nearestLying(person.at, person.sight, way.thing, 0).has_value();
  });
}

std::vector<Need> Sim::pressing(const Person& person, bool early) {
  std::vector<Need> found;
  // Against how much of each it takes to press, as they aren't alike
  std::array<bool, needs.size()> urgent{};
  const auto badness = [&](Need need) {
    return std::pair(urgent.at(static_cast<std::size_t>(need)),
                     std::uint64_t{person.levels.of(need, ticks)} * 1000 / kind(need).presses);
  };
  for (std::size_t i = 0; i < needs.size(); ++i) {
    const auto need = static_cast<Need>(i);
    urgent.at(i) = mustLeave(person, need);
    if (urgent.at(i) || person.levels.of(need, ticks) >= (early ? kind(need).slowsFrom : kind(need).presses))
      found.push_back(need);
  }
  std::ranges::stable_sort(found, std::ranges::greater{}, badness);
  return found;
}

void Sim::attend(Person& person, std::uint32_t number, When when) {
  const bool early = when != When::pressed;
  const auto all = pressing(person, early);
  if (all.empty()) return;
  // One at a time, or they'd go back and forth
  const bool busy =
      std::ranges::any_of(person.jobs, [](const Job& job) { return needFor(job.kind).has_value(); });
  // But someone who could die of it has what they carry, or they'd starve on the way to bed with a full bag
  const auto canNow = [&](Need need) {
    return kind(need).kills > 0 &&
           std::ranges::none_of(person.jobs, [&](const Job& job) { return needFor(job.kind) == need; }) &&
           std::ranges::any_of(kind(need).ways, [&](const Way& way) {
             return way.where == Way::Where::carried && person.carried.has(way.thing);
           });
  };
  if (busy && (early || std::ranges::none_of(all, canNow))) return;
  std::optional<Job> found;
  for (const auto need : all) {
    if (busy && !canNow(need)) continue;
    // What's used up goes further the more they need it, and there's nothing they'd have to break off for it
    if (when == When::idle && std::ranges::any_of(kind(need).ways, &Way::usedUp)) continue;
    if (when != When::passing && person.levels.waits(need, ticks)) continue;
    const auto [job, worth] = wayFor(person, number, need);
    if (worth == 0 && !early) {
      found = lookingFor(person, need);
      if (found) break;
      person.levels.waitUntil(need, ticks + beforeLooking);
      continue;
    }
    // Early, not for less than they'd get wherever they are by the time it presses, but there may be
    // something here for the next one
    if (early && worth <= std::uint64_t{easesLater(person, need)} * worthOfOne) continue;
    found = job;
    break;
  }
  if (!found) return;
  // The goal works out where to go on from once they're back, as others may have done this step by then. But
  // what they've come to the chest for is still to be brought.
  const auto isDone = [](const Job& job) {
    return job.part == Job::Part::step && !job.isGoal() && job.kind != Job::Kind::fetch;
  };
  while (!person.jobs.empty() && isDone(person.jobs.front())) person.jobs.pop_front();
  if (person.jobs.empty()) {
    person.jobs.push_back(*found);
  } else {
    putOff(person.jobs, *found, person.at);
  }
  startOver(person);
  claim(*found, number);
}

std::optional<Job> Sim::lookingFor(const Person& person, Need need) {
  const auto& all = kind(need).ways;
  const auto lying = std::ranges::find(all, Way::Where::lying, &Way::where);
  if (lying == all.end()) return std::nullopt;
  const auto ground = furtherOut(person.at);
  if (!ground) return std::nullopt;
  return Job{.kind = actionFor(need),
             .at = {ground->x, ground->y - 1},
             .way = static_cast<std::uint8_t>(lying - all.begin())};
}

std::uint32_t Sim::easesLater(const Person& person, Need need) {
  std::uint32_t most = 1; // as it goes up by that by itself, so less is no gain
  for (const auto& way : kind(need).ways) {
    if (way.isPlace()) continue;
    const bool brings =
        way.where == Way::Where::anywhere || person.carried.has(way.thing) ||
        std::ranges::any_of(person.jobs, [&way](const Job& job) {
          return job.kind == Job::Kind::pick && job.part == Job::Part::need && job.material == way.thing;
        });
    if (brings) most = std::max(most, way.eases);
  }
  return most;
}

Sim::Choice Sim::wayFor(const Person& person, std::uint32_t number, Need need) {
  const auto& all = kind(need).ways;
  // Someone who has to leave before it presses is after what it will be by the time they get there
  const std::uint64_t level =
      std::max(person.levels.of(need, ticks), mustLeave(person, need) ? kind(need).presses : 0);
  // Past this the ground where they are is about as good, for the time it takes
  const Point from{person.at.x - lookAround, person.at.y - rowsAround};
  const Point to{person.at.x + lookAround, person.at.y + rowsAround};
  const auto first = World::placeOf(from.x, from.y), last = World::placeOf(to.x, to.y);
  Job best{.kind = actionFor(need), .at = person.at};
  std::uint64_t bestWorth = 0;
  for (std::size_t i = 0; i < all.size(); ++i) {
    const auto& way = all[i];
    if (level <= way.downTo) continue;
    const std::uint64_t gain = level - way.downTo;
    // The checks come last, as most places are too far away to be any better
    const auto consider = [&](Point at, const auto& free, std::uint32_t room = 1) {
      const auto there = std::uint64_t{stepsLeft(person.at, at)} * walking;
      const auto back = std::uint64_t{stepsLeft(at, person.at)} * walking;
      const auto worth = gain * worthOfOne / (there + gain / way.eases + back + 1);
      if (worth <= bestWorth || othersAt(at, number) >= room || !free()) return;
      bestWorth = worth;
      best.at = at;
      best.way = static_cast<std::uint8_t>(i);
    };
    switch (way.where) {
    case Way::Where::thing:
      for (auto y = first.y; y <= last.y; ++y) {
        for (auto x = first.x; x <= last.x; ++x) {
          for (const auto& thing : world.things({x, y})) {
            if (thing.what != way.thing) continue;
            const Point at{thing.x, thing.y};
            consider(at, [&] { return holds(person, way, at); });
          }
        }
      }
      break;
    case Way::Where::indoors:
      for (const auto which : goalsNear(from, to)) {
        const auto& each = shared[which];
        if (!each.done() || !each.goal.isRoom()) continue;
        const auto& [corner, size] = std::tie(each.goal.corner, each.goal.size);
        for (auto x = corner.x; x < corner.x + size.wide; ++x) {
          const Point at{x, corner.y + size.tall - 1};
          consider(at, [&] {
            return !blocked(world, at) && stands(world, at) && world.thingAt(at.x, at.y) == nullptr;
          });
        }
      }
      break;
    case Way::Where::lying:
      for (const auto at : lyingInSight(person, number, way.thing))
        consider(at, [&] { return holds(person, way, at); }, world.lying(at.x, at.y, way.thing));
      break;
    case Way::Where::chest:
      if (const auto count = std::min<std::uint64_t>(hoard.count(way.thing), people.size()); count > 0)
        consider(home, [&] { return holds(person, way, home); }, static_cast<std::uint32_t>(count));
      break;
    case Way::Where::carried:
    case Way::Where::anywhere:
      if (!holds(person, way, person.at)) break;
      // Nobody can take this from them
      if (const auto worth = gain * worthOfOne / (gain / way.eases + 1); worth > bestWorth) {
        bestWorth = worth;
        best.at = person.at;
        best.way = static_cast<std::uint8_t>(i);
      }
      break;
    }
  }
  return {.job = best, .worth = bestWorth};
}

std::optional<Point> Sim::fruitOn(Point foot) {
  if (world.front(foot.x, foot.y) != Tile::trunk) return std::nullopt;
  auto top = foot.y;
  while (world.front(foot.x, top - 1) == Tile::trunk) --top;
  const Point at{foot.x + fruiting.across, top + fruiting.down};
  return world.front(at.x, at.y) == Tile::fruit ? std::optional(at) : std::nullopt;
}

std::vector<Point> Sim::lyingInSight(const Person& person, std::uint32_t number, Tile what) {
  std::vector<Point> found;
  for (auto x = person.at.x - farthestTree; x <= person.at.x + farthestTree; ++x) {
    if (!World::holds(World::placeOf(x, person.at.y))) continue;
    if (const auto at = footIn(x); world.lying(at.x, at.y, what) > 0) found.push_back(at);
  }
  if (const auto near = nearestLying(person.at, person.sight, what, number)) found.push_back(*near);
  return found;
}

std::uint32_t Sim::wantsToPack(const Person& person, Tile what) {
  if (person.jobs.empty()) return 0; // they can go for it when they need it
  // With one slot left for what they dig, the earth on the way down would fill it, and they'd turn back at
  // the first rock, for good
  if (!person.carried.has(what) && person.carried.emptySlots() <= slotsToDig) return 0;
  return packsOf(what);
}

void Sim::makeRoomToPack(Person& person, std::uint32_t number) {
  for (std::size_t i = 0; i < kinds.size(); ++i) {
    const auto what = static_cast<Tile>(i);
    if (packsOf(what) == 0 || person.carried.has(what)) continue;
    if (hoard.count(what) == 0 && !nearestToPack(person, number, what)) continue;
    // What they can do without best first. Most of the ladders and earth they'd have for the way are spare.
    for (const auto spare : {Tile::torch, Tile::coal, Tile::earth, Tile::ladder}) {
      if (person.carried.emptySlots() > slotsToDig) break;
      const auto leaves = std::min(person.carried.count(spare), mostInSlot);
      person.carried.remove(spare, leaves);
      hoard.add(spare, leaves);
    }
  }
}

void Sim::stockUp(Person& person, std::uint32_t number) {
  if (reaches(world, person.at, home)) {
    pack(person);
    // With a bag too full for any, they'd be back for more before they got far, time after time
    bool has = false, could = false;
    for (const auto& way : kind(Need::hunger).ways) {
      if (way.where != Way::Where::carried) continue;
      has |= person.carried.has(way.thing);
      could |= hoard.count(way.thing) > 0;
    }
    if (could && !has && !person.jobs.empty() && person.jobs.front().kind != Job::Kind::unload) {
      goUnload(person); // which packs some once there's room
      return;
    }
  }
  packUp(person, number);
}

void Sim::pack(Person& person) {
  for (std::size_t i = 0; i < kinds.size(); ++i) {
    const auto what = static_cast<Tile>(i);
    const auto wants = wantsToPack(person, what);
    if (const auto has = person.carried.count(what); has < wants)
      hoard.giveTo(person.carried, what, wants - has);
  }
}

std::optional<Point> Sim::nearestToPack(const Person& person, std::uint32_t number, Tile what) {
  std::optional<Point> nearest;
  for (const auto at : lyingInSight(person, number, what)) {
    const auto steps = stepsLeft(person.at, at);
    if (steps > packingReach || (nearest && steps >= stepsLeft(person.at, *nearest))) continue;
    if (othersAt(at, number) < world.lying(at.x, at.y, what) && stands(world, at)) nearest = at;
  }
  return nearest;
}

void Sim::packUp(Person& person, std::uint32_t number, std::uint32_t besides) {
  for (std::size_t i = 0; i < kinds.size(); ++i) {
    const auto what = static_cast<Tile>(i);
    const auto wants = wantsToPack(person, what) + (what == Tile::fruit ? besides : 0);
    const auto has = person.carried.count(what);
    if (has >= wants || !person.carried.hasRoom(what)) continue;
    const auto at = nearestToPack(person, number, what);
    if (!at) continue;
    putOff(person.jobs, {.kind = Job::Kind::pick, .at = *at, .material = what, .left = wants - has},
           person.at);
    startOver(person);
  }
}

Sim::Food Sim::food() {
  const auto& need = kind(Need::hunger);
  // What anyone can have, with how many ticks it is from a meal of it to the next
  std::vector<std::pair<std::uint64_t, std::uint64_t>> pooled;
  Food found;
  for (const auto& way : need.ways) {
    if (way.where != Way::Where::chest) continue;
    const auto stored = hoard.count(way.thing);
    std::uint64_t lying = 0;
    for (auto x = home.x - farthestTree; x <= home.x + farthestTree; ++x) {
      const auto at = footIn(x);
      lying += world.lying(at.x, at.y, way.thing);
    }
    found.stored += stored;
    found.lying += lying;
    pooled.emplace_back(stored + lying, need.presses - way.downTo);
  }
  // Whoever is hungry first eats first, and of those who are already, the hungriest
  struct Eater {
    std::uint64_t in;    // ticks until they next eat
    std::uint32_t level; // by then
    bool operator<(const Eater& other) const {
      return std::tuple(other.in, level) < std::tuple(in, other.level);
    }
  };
  std::priority_queue<Eater> eaters;
  for (const auto& person : people) {
    if (!person.alive()) {
      ++found.dead;
      continue;
    }
    ++found.people;
    const auto level = person.levels.of(Need::hunger, ticks);
    Eater eater{.in = need.presses - std::min(level, need.presses), .level = std::max(level, need.presses)};
    // What they have on them comes first
    for (const auto& way : need.ways) {
      const auto has = way.where == Way::Where::carried ? person.carried.count(way.thing) : 0;
      if (has == 0) continue;
      found.carried += has;
      eater.in += std::uint64_t{has} * (need.presses - way.downTo);
      eater.level = need.presses;
    }
    eaters.push(eater);
  }
  while (!eaters.empty()) {
    const auto next = eaters.top();
    const auto meal = std::ranges::find_if(pooled, [](const auto& each) { return each.first > 0; });
    if (meal == pooled.end()) {
      found.lasts = next.in + need.kills - std::min(next.level, need.kills);
      break;
    }
    eaters.pop();
    --meal->first;
    eaters.push({.in = next.in + meal->second, .level = need.presses});
  }
  return found;
}

void Sim::useUp(Person& person, const Way& way, Point at, std::uint32_t number) {
  switch (way.where) {
  case Way::Where::lying:
    world.pickUp(at.x, at.y, way.thing, 1);
    stir(at, number);
    break;
  case Way::Where::chest: hoard.remove(way.thing); break;
  case Way::Where::carried: person.carried.remove(way.thing); break;
  case Way::Where::thing:
  case Way::Where::indoors:
  case Way::Where::anywhere: break; // these stay
  }
}

bool Sim::isHome(Point at) const {
  return std::ranges::any_of(goalsAt(at), [&](std::uint32_t which) {
    const auto& each = shared[which];
    return each.done() && each.goal.isRoom() && each.goal.covers(at) && !each.goal.keeps(at) &&
           !each.goal.doorway(at);
  });
}

bool Sim::holds(const Person& person, const Way& way, Point at) {
  switch (way.where) {
  case Way::Where::thing: {
    const auto* thing = world.thingAt(at.x, at.y);
    return thing != nullptr && thing->what == way.thing && Point{thing->x, thing->y} == at &&
           (!way.housed || isHome(at));
  }
  case Way::Where::indoors: return isHome(at);
  case Way::Where::lying: return stands(world, at) && world.lying(at.x, at.y, way.thing) > 0;
  case Way::Where::chest: return at == home && stands(world, at) && hoard.count(way.thing) > 0;
  case Way::Where::carried: return person.carried.has(way.thing);
  case Way::Where::anywhere: return true;
  }
  return false;
}

void Sim::claim(const Job& job, std::uint32_t number) {
  const auto need = needFor(job.kind);
  if (!need || !kind(*need).ways[job.way].isPlace()) return;
  auto& those = keptFor[{job.at.x, job.at.y}];
  std::erase_if(those, [&](std::uint32_t each) { return each == number || !keeps(each, job.at); });
  those.push_back(number);
}

bool Sim::keeps(std::uint32_t number, Point at) const {
  return std::ranges::any_of(people[number - 1].jobs, [at](const Job& job) {
    const auto need = needFor(job.kind);
    return need && job.at == at && kind(*need).ways[job.way].isPlace();
  });
}

std::uint32_t Sim::othersAt(Point at, std::uint32_t by) const {
  const auto found = keptFor.find({at.x, at.y});
  if (found == keptFor.end()) return 0;
  // Some may have been told to stop since, or be done with it
  return static_cast<std::uint32_t>(std::ranges::count_if(
      found->second, [&](std::uint32_t each) { return each != by && keeps(each, at); }));
}

bool Sim::settle(Person& person) {
  auto& job = person.jobs.front();
  const auto need = needFor(job.kind);
  if (!need) return false;
  const auto& all = kind(*need).ways;
  const auto here = std::ranges::find_if(
      all, [&](const Way& way) { return !way.isPlace() && holds(person, way, person.at); });
  if (here == all.end()) return false;
  job.at = person.at;
  job.way = static_cast<std::uint8_t>(here - all.begin());
  startOver(person);
  return true;
}

void Sim::makeDo(Person& person) {
  if (const auto need = needFor(person.jobs.front().kind))
    person.levels.waitUntil(*need, ticks + beforeLooking); // or someone idle would only try again
  if (settle(person)) return;
  person.jobs.pop_front();
  startOver(person);
}

bool Sim::meet(Person& person) {
  auto& job = person.jobs.front();
  const auto need = needFor(job.kind);
  if (!need) return false;
  const auto& all = kind(*need).ways;
  // Wherever they've ended up will do, if they've nowhere better, or if that has been built over or dug away.
  // Without its floor they'd fall through it each time they got there.
  const bool gone = blocked(world, job.at) || !stands(world, job.at);
  if ((!all[job.way].isPlace() || gone) && !settle(person)) return false;
  if (person.at != job.at) return true;
  // What they came for may be gone, or they came to look and there was none, and then they make do with the
  // next best that's here
  const auto rest = all.subspan(job.way);
  const auto here = std::ranges::find_if(rest, [&](const Way& way) { return holds(person, way, job.at); });
  if (here == rest.end()) return false;
  job.way += static_cast<std::uint8_t>(here - rest.begin());
  const auto& way = all[job.way];
  const auto level = person.levels.of(*need, ticks);
  if (level <= way.downTo) return false;
  person.path.clear();
  begin(person, doingFor(*need), person.at,
        way.usedUp ? (level - way.downTo + way.eases - 1) / way.eases : stretch);
  return true;
}

void Sim::ease(Person& person, std::uint32_t number) {
  const auto& job = person.jobs.front();
  const auto need = needFor(job.kind);
  if (!need) return;
  const auto& way = kind(*need).ways[job.way];
  if (way.usedUp) {
    if (!holds(person, way, job.at)) return; // it went while they were at it
    useUp(person, way, job.at, number);
  }
  const auto level = person.levels.of(*need, person.start);
  const auto eased = std::uint64_t{way.eases} * (ticks - person.start);
  const auto left = level > eased ? level - static_cast<std::uint32_t>(eased) : 0;
  // Which someone who's better off than this already doesn't lose
  person.levels.set(*need, std::max(left, std::min(level, way.downTo)), ticks);
}

}
