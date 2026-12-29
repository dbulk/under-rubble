// How people see to their own needs, which goes only by the list in needs.hpp. When one presses they choose a
// way to meet it, once, and put off what they're doing for a job like any other. Ways are weighed in time:
// how much of the need goes for each tick that it takes, with getting there and back. So a bed close by is
// better than the ground, and one that's very far away isn't.
#include "needs.hpp"

#include "random.hpp"
#include "sim.hpp"
#include "trees.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace core {

namespace {

constexpr std::uint64_t worthOfOne = 1000; // what a way is worth that eases a need by 1 a tick, all told
constexpr std::uint32_t stretch = ticksPerSecond; // ticks, before they notice that the bed is gone, say

/** Each floor of what a goal made, as a goal of its own */
std::vector<Job> floorsOf(const Job& goal) {
  if (goal.kind != Job::Kind::house) return {goal};
  return {goal.floor(0), goal.floor(1)};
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

std::vector<Need> Sim::pressing(const Person& person, bool early) const {
  std::vector<Need> found;
  // Against how much of each it takes to press, as they aren't alike
  const auto badness = [&](Need need) {
    return std::uint64_t{person.levels.of(need, ticks)} * 1000 / kind(need).presses;
  };
  for (std::size_t i = 0; i < needs.size(); ++i) {
    const auto need = static_cast<Need>(i);
    if (person.levels.of(need, ticks) >= (early ? kind(need).slowsFrom : kind(need).presses))
      found.push_back(need);
  }
  std::ranges::stable_sort(found, std::ranges::greater{}, badness);
  return found;
}

void Sim::attend(Person& person, std::uint32_t number, bool early) {
  const auto all = pressing(person, early);
  if (all.empty()) return;
  // One at a time, or they'd go back and forth
  if (std::ranges::any_of(person.jobs, [](const Job& job) { return needFor(job.kind).has_value(); })) return;
  std::optional<Job> found;
  for (const auto need : all) {
    const auto [job, worth] = wayFor(person, number, need);
    // Early, not for less than they'd get wherever they are by the time it presses, but there may be
    // something here for the next one
    if (early && worth <= std::uint64_t{kind(need).ways.back().eases} * worthOfOne) continue;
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

Sim::Choice Sim::wayFor(const Person& person, std::uint32_t number, Need need) {
  const auto& all = kind(need).ways;
  const std::uint64_t level = person.levels.of(need, ticks);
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
      if (worth <= bestWorth || isTaken(at, number, room) || !free()) return;
      bestWorth = worth;
      best.at = at;
      best.way = static_cast<std::uint8_t>(i);
    };
    switch (way.where) {
    case Way::Where::thing:
      for (const auto& thing : world.all(way.thing)) {
        const Point at{thing.x, thing.y};
        consider(at, [&] { return holds(way, at); });
      }
      break;
    case Way::Where::indoors:
      for (const auto& goal : made) {
        for (const auto& floor : floorsOf(goal)) {
          for (auto x = floor.corner.x; x < floor.corner.x + floor.size.wide; ++x) {
            const Point at{x, floor.corner.y + floor.size.tall - 1};
            consider(at, [&] {
              return !blocked(world, at) && stands(world, at) && world.thingAt(at.x, at.y) == nullptr;
            });
          }
        }
      }
      break;
    case Way::Where::lying: {
      const auto look = [&](Point at) {
        if (const auto count = world.lying(at.x, at.y, way.thing); count > 0)
          consider(at, [&] { return holds(way, at); }, count);
      };
      // On the ground they see as far as they see trees
      for (auto x = person.at.x - farthestTree; x <= person.at.x + farthestTree; ++x) {
        if (World::holds(World::placeOf(x, person.at.y))) look(footIn(x));
      }
      if (const auto near = nearestLying(person.at, person.sight, way.thing, number)) look(*near);
      break;
    }
    case Way::Where::anywhere:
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

void Sim::useUp(const Way& way, Point at, std::uint32_t number) {
  switch (way.where) {
  case Way::Where::lying:
    world.pickUp(at.x, at.y, way.thing, 1);
    stir(at, number);
    break;
  case Way::Where::thing:
  case Way::Where::indoors:
  case Way::Where::anywhere: break; // these stay
  }
}

bool Sim::isHome(Point at) const {
  return std::ranges::any_of(
      made, [at](const Job& goal) { return goal.covers(at) && !goal.keeps(at) && !goal.doorway(at); });
}

bool Sim::holds(const Way& way, Point at) {
  switch (way.where) {
  case Way::Where::thing: {
    const auto* thing = world.thingAt(at.x, at.y);
    return thing != nullptr && thing->what == way.thing && Point{thing->x, thing->y} == at &&
           (!way.housed || isHome(at));
  }
  case Way::Where::indoors: return isHome(at);
  case Way::Where::lying: return stands(world, at) && world.lying(at.x, at.y, way.thing) > 0;
  case Way::Where::anywhere: return true;
  }
  return false;
}

void Sim::claim(const Job& job, std::uint32_t number) {
  const auto need = needFor(job.kind);
  if (!need || kind(*need).ways[job.way].where == Way::Where::anywhere) return;
  auto& those = keptFor[{job.at.x, job.at.y}];
  std::erase_if(those, [&](std::uint32_t each) { return each == number || !keeps(each, job.at); });
  those.push_back(number);
}

bool Sim::keeps(std::uint32_t number, Point at) const {
  return std::ranges::any_of(people[number - 1].jobs, [at](const Job& job) {
    const auto need = needFor(job.kind);
    return need && job.at == at && kind(*need).ways[job.way].where != Way::Where::anywhere;
  });
}

bool Sim::isTaken(Point at, std::uint32_t by, std::uint32_t room) const {
  const auto found = keptFor.find({at.x, at.y});
  if (found == keptFor.end()) return false;
  // Some may have been told to stop since, or be done with it
  const auto others =
      std::ranges::count_if(found->second, [&](std::uint32_t each) { return each != by && keeps(each, at); });
  return std::cmp_greater_equal(others, room);
}

void Sim::settle(Person& person) {
  auto& job = person.jobs.front();
  const auto need = needFor(job.kind);
  if (!need) return;
  job.at = person.at;
  job.way = static_cast<std::uint8_t>(kind(*need).ways.size() - 1);
  startOver(person);
}

bool Sim::meet(Person& person) {
  auto& job = person.jobs.front();
  const auto need = needFor(job.kind);
  if (!need) return false;
  const auto& all = kind(*need).ways;
  // Wherever they've ended up will do, if they've nowhere better, or if that has been built over or dug away.
  // Without its floor they'd fall through it each time they got there.
  if (all[job.way].where == Way::Where::anywhere || blocked(world, job.at) || !stands(world, job.at))
    settle(person);
  if (person.at != job.at) return true;
  // What they came for may be gone, and then they make do with the next best that's here
  while (!holds(all[job.way], job.at)) ++job.way;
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
    if (!holds(way, job.at)) return; // it went while they were at it
    useUp(way, job.at, number);
  }
  const auto level = person.levels.of(*need, person.start);
  const auto eased = std::uint64_t{way.eases} * (ticks - person.start);
  const auto left = level > eased ? level - static_cast<std::uint32_t>(eased) : 0;
  // Which someone who's better off than this already doesn't lose
  person.levels.set(*need, std::max(left, std::min(level, way.downTo)), ticks);
}

}
