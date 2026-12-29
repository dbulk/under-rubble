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
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace core {

namespace {

constexpr std::uint32_t everyone = 1000;                     // how short they are when nobody has any
constexpr std::uint32_t afterGivingUp = 60 * ticksPerSecond; // ticks, before they take on something else
constexpr std::int32_t clearOfChest = 6;                     // columns, so that people can get to it
constexpr std::int32_t apart = 4;                            // columns between two sites, to get past
constexpr std::int32_t furthestSite = 2048;                  // columns from the chest
constexpr std::int32_t steepest = 1; // rows that the ground may rise or fall from one end to the other

/** Whether two goals would be in each other's way, with room to get past */
bool crowds(const Job& goal, Point corner, Size size) {
  return corner.x - apart < goal.corner.x + goal.size.wide + 1 &&
         goal.corner.x - 1 < corner.x + size.wide + apart && corner.y - 1 <= goal.corner.y + goal.size.tall &&
         goal.corner.y - 1 <= corner.y + size.tall;
}

}

std::vector<Job> Sim::underway() {
  std::vector<Job> found;
  std::erase_if(building, [&](std::uint32_t number) {
    bool any = false;
    for (const auto& job : people[number - 1].jobs) {
      if (!job.isUnderway()) continue;
      any = true;
      const bool shared = std::ranges::any_of(found, [&job](const Job& each) {
        return each.kind == job.kind && each.corner == job.corner && each.size == job.size;
      });
      if (!shared) found.push_back(job);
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

std::uint32_t Sim::shortOf(const Care& care) {
  switch (care.what) {
  case Care::What::beds: {
    const auto now = society();
    const auto has = now.beds + now.bedsComing;
    if (has >= now.people) return 0;
    return std::max<std::uint32_t>(
        1, static_cast<std::uint32_t>(std::uint64_t{now.people - has} * everyone / now.people));
  }
  }
  return 0;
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
    // Not in a tree either, as those feed people, nor where someone has put something
    for (auto y = corner.y - 1; y <= footIn(x).y; ++y) {
      if (world.front(x, y) != Tile::air || !vacant({x, y})) return std::nullopt;
    }
  }
  return corner;
}

std::optional<Point> Sim::siteFor(const Person& person, Size size) {
  auto others = underway();
  others.insert(others.end(), made.begin(), made.end());
  for (auto away = clearOfChest; away <= furthestSite; ++away) {
    for (const auto left : {home.x + away, home.x - away - size.wide + 1}) {
      const auto corner = cornerAt(left, size);
      if (!corner) continue;
      if (std::ranges::any_of(others, [&](const Job& goal) { return crowds(goal, *corner, size); })) continue;
      if (person.gaveUp.tick != 0 && person.gaveUp.at == *corner) continue; // it would go no better
      return corner;
    }
  }
  return std::nullopt;
}

void Sim::takeOn(Person& person, std::uint32_t number) {
  if (person.gaveUp.tick != 0 && ticks < person.gaveUp.tick + afterGivingUp) return;
  // What's needed most first, and of those that are as bad, the first in the list
  std::vector<std::pair<std::uint64_t, const Care*>> wanted;
  for (const auto& care : caresOf(person.role)) {
    if (const auto much = std::uint64_t{shortOf(care)} * care.counts; much > 0)
      wanted.emplace_back(much, &care);
  }
  std::ranges::stable_sort(wanted, std::ranges::greater{}, [](const auto& each) { return each.first; });
  for (const auto& [much, care] : wanted) {
    const auto corner = siteFor(person, care->size);
    if (!corner) continue;
    pursue(person, number, goalAt(care->goal, *corner, care->size, care->material));
    return;
  }
}

void Sim::pursue(Person& person, std::uint32_t number, const Job& goal) {
  person.jobs.push_back(goal);
  building.insert(number);
}

void Sim::beIdle(Person& person, std::uint32_t number) {
  if ((ticks + number) % ticksPerSecond != 0) return;
  attend(person, number, When::idle);
  if (person.jobs.empty()) takeOn(person, number);
}

}
