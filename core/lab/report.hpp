#pragma once

#include "replay.hpp"
#include "trees.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <optional>
#include <print>
#include <span>
#include <string_view>
#include <vector>

/** What people did with their time in a run, to tell whether a change made them any better at it */
namespace report {

/** What someone is about. Home is a trip to the chest that they thought of themselves, as their bag is full,
 * and back is the walk from there to where they were. Wood is a trip for some. Rest is seeing to a need of
 * their own, and going to where they do. */
enum class Errand : std::uint8_t { nothing, work, home, back, wood, rest };

inline Errand errandOf(const core::Person& person) {
  if (person.jobs.empty()) return Errand::nothing;
  // Making a pickaxe or planting is part of what they were about, which is behind it and its way back.
  // Picking up food to take along isn't, but for the one that they're about to plant.
  std::size_t aside = 0;
  for (; aside + 2 < person.jobs.size(); aside += 2) {
    const auto& each = person.jobs.at(aside);
    const bool picks = each.kind == core::Job::Kind::pick && each.part == core::Job::Part::need;
    if (picks && person.jobs.at(aside + 2).kind != core::Job::Kind::place) return Errand::rest;
    const bool plants = picks || (each.kind == core::Job::Kind::place && each.part == core::Job::Part::need);
    if (each.kind != core::Job::Kind::craft && !plants) break;
  }
  const auto& job = person.jobs.at(aside);
  if (core::needFor(job.kind)) return Errand::rest;
  if (job.part == core::Job::Part::back) return Errand::back;
  if (job.kind == core::Job::Kind::gather) return Errand::wood;
  const bool home = job.part == core::Job::Part::need && job.kind == core::Job::Kind::unload;
  return home ? Errand::home : Errand::work;
}

/** Whether they're on a trip to the chest to make room, which goes on while they put it off for something */
inline bool onTrip(const core::Person& person) {
  for (const auto& job : person.jobs) {
    if (job.part != core::Job::Part::need && job.part != core::Job::Part::back) return false;
    if (job.part == core::Job::Part::need && job.kind == core::Job::Kind::unload) return true;
  }
  return false;
}

/** Counts what happens in each tick by comparing before and after, so that the simulation needn't keep count
 */
class Watcher {
public:
  using Doing = core::Person::Doing;

  /** The most tiles dug and placed on a trip that only mended the way */
  static constexpr std::uint64_t few = 10;

  struct Counts {
    /** Ticks, of everyone who has had something to do, by Errand and Doing. Doing nothing on an errand is
     * waiting for someone, or having just given up on something. The dead aren't counted. */
    std::array<std::array<std::uint64_t, 7>, 6> spent{};
    std::uint64_t dug = 0;
    std::uint64_t dugHome = 0;
    /** Of those, how many they had no room for */
    std::uint64_t lost = 0;
    std::uint64_t placed = 0;
    std::uint64_t placedHome = 0;
    /** Tools made, and the tiles that went into them */
    std::uint64_t tools = 0;
    std::uint64_t used = 0;
    std::uint64_t benches = 0;
    /** Torches made to work by, and those put up */
    std::uint64_t torches = 0;
    std::uint64_t lights = 0;
    // Fruit isn't in any of the rest. How many were planted and eaten
    std::uint64_t planted = 0;
    std::uint64_t eaten = 0;
    /** Of those, how many they had on them, and how many tiles down that was, from the chest, all told */
    std::uint64_t brought = 0;
    std::uint64_t broughtDown = 0;
    /** How many died, and the tick of the first, or 0 */
    std::uint64_t died = 0;
    std::uint64_t firstDied = 0;
    /** Ticks that each of them was so hungry that it slows them no further */
    std::uint64_t famished = 0;
    /** How many percent longer work took each of them for their needs, added up over every tick */
    std::uint64_t slowed = 0;
    /** Trips home that are over, those that got there, and those of them with nothing to dig or place */
    std::uint64_t trips = 0;
    std::uint64_t arrived = 0;
    std::uint64_t open = 0;
    /** And those with only a few, so that most of the way was there already */
    std::uint64_t mended = 0;
    /** Tiles dug and placed on those that are over */
    std::uint64_t dugOnTrips = 0;
    std::uint64_t placedOnTrips = 0;
  };

  void before(core::Sim& sim) {
    done.clear();
    makers.clear();
    lighting.clear();
    eating.clear();
    for (std::uint32_t number = 1; const auto* person = sim.person(number); ++number) {
      if (number > people.size()) people.emplace_back();
      auto& known = people[number - 1];
      known.errand = errandOf(*person);
      const bool follows = !person->jobs.empty() && person->jobs.front().kind == core::Job::Kind::make;
      const bool lights = !person->jobs.empty() && person->jobs.front().material == core::Tile::torch &&
                          person->jobs.front().part == core::Job::Part::need;
      if (lights && person->doing != Doing::nothing && person->end == sim.now() + 1)
        lighting.push_back({.who = number, .had = person->carried.count(core::Tile::torch)});
      if (person->doing == Doing::crafting && !follows && person->end == sim.now() + 1)
        makers.push_back({.who = number,
                          .benches = person->carried.count(core::Tile::bench),
                          .had = person->carried.tool()});
      if (person->doing == Doing::eating && person->end == sim.now() + 1)
        eating.push_back({.who = number, .way = person->jobs.front().way, .had = hunger(sim, *person)});
      const bool changes = person->doing == Doing::digging || person->doing == Doing::placing;
      if (!changes || person->end != sim.now() + 1) continue;
      const auto what = sim.land().front(person->to.x, person->to.y);
      // Cutting a tree brings down all of it that's above
      const bool plants = person->doing == Doing::digging ? core::isYoung(what) || what == core::Tile::grain
                                                          : core::isSeed(person->jobs.front().material);
      std::uint32_t tiles = !plants && (core::kept(what) || person->doing == Doing::placing) ? 1 : 0;
      while (what == core::Tile::trunk &&
             sim.land().front(person->to.x, person->to.y - static_cast<std::int32_t>(tiles)) == what)
        ++tiles;
      auto bag = person->carried;
      const auto lost = bag.add(what, tiles);
      done.push_back({.who = number,
                      .at = person->to,
                      .was = what,
                      .digging = person->doing == Doing::digging,
                      .tiles = tiles,
                      .lost = lost});
    }
  }

  void after(core::Sim& sim) {
    std::vector<core::Point> changed;
    for (const auto& [who, at, was, digging, tiles, lost] : done) {
      if (digging && tiles == 0) continue; // it was gone already, and someone may be planting there
      // Someone else may have got there first, or it couldn't be done any more
      if (sim.land().front(at.x, at.y) == was || std::ranges::contains(changed, at)) continue;
      changed.push_back(at);
      if (!digging && core::isYoung(sim.land().front(at.x, at.y))) {
        ++counts.planted;
        continue;
      }
      auto& known = people[who - 1];
      const bool home = known.errand == Errand::home;
      (digging ? counts.dug : counts.placed) += digging ? tiles : 1;
      if (digging) counts.lost += lost;
      if (!home) continue;
      (digging ? counts.dugHome : counts.placedHome) += digging ? tiles : 1;
      (digging ? known.dug : known.placed) += digging ? tiles : 1;
    }
    for (const auto& [who, way, had] : eating) {
      const auto has = hunger(sim, *sim.person(who));
      if (has >= had) continue; // someone else had it first
      if (core::kind(core::Need::hunger).ways[way].where == core::Way::Where::carried) {
        ++counts.brought;
        counts.broughtDown +=
            static_cast<std::uint64_t>(std::max(0, sim.person(who)->at.y - sim.chestAt().y));
      }
      ++counts.eaten;
    }
    for (const auto& [who, had] : lighting) {
      const auto has = sim.person(who)->carried.count(core::Tile::torch);
      if (has > had) {
        counts.torches += has - had;
        for (const auto& part : core::recipeFor(core::Tile::torch)->from) counts.used += part.needs;
      } else if (has < had) {
        ++counts.lights;
      }
    }
    for (const auto& [who, benches, had] : makers) {
      const auto& bag = sim.person(who)->carried;
      if (bag.count(core::Tile::bench) > benches) {
        ++counts.benches;
        counts.used += core::woodInBench - 1; // as they carry the bench itself
        continue;
      }
      if (bag.tool() == had) continue; // it came to nothing
      ++counts.tools;
      counts.used += core::woodInTool + core::headInTool;
    }
    for (std::uint32_t number = 1; const auto* person = sim.person(number); ++number) {
      if (number > people.size()) people.emplace_back();
      auto& known = people[number - 1];
      if (!person->alive()) {
        if (person->start != sim.now()) continue;
        ++counts.died;
        if (counts.firstDied == 0) counts.firstDied = sim.now();
        continue;
      }
      const auto errand = errandOf(*person);
      counts.slowed += person->levels.slower(sim.now());
      counts.famished += hunger(sim, *person) >= core::kind(core::Need::hunger).most ? 1 : 0;
      known.began |= errand != Errand::nothing;
      if (known.began) ++counts.spent.at(index(errand)).at(index(person->doing));
      const bool trip = onTrip(*person);
      if (trip == known.trip) continue;
      known.trip = trip;
      if (trip) known.dug = known.placed = 0;
      if (trip) continue;
      ++counts.trips;
      counts.dugOnTrips += known.dug;
      counts.placedOnTrips += known.placed;
      if (!core::reaches(sim.land(), person->at, sim.chestAt())) continue;
      ++counts.arrived;
      const auto made = known.dug + known.placed;
      if (made == 0)
        ++counts.open;
      else if (made <= few)
        ++counts.mended;
    }
  }

  [[nodiscard]] const Counts& soFar() const { return counts; }

private:
  struct Known {
    Errand errand = Errand::nothing; // before this tick
    bool began = false;              // they've had something to do
    bool trip = false;               // they're on one to the chest, or have put it off
    std::uint64_t dug = 0;           // on this trip home
    std::uint64_t placed = 0;
  };
  /** A tile that someone finishes with in this tick */
  struct Done {
    std::uint32_t who;
    core::Point at;
    core::Tile was;
    bool digging;
    /** How many come out, and how many of those they've no room for */
    std::uint32_t tiles;
    std::uint32_t lost;
  };
  std::vector<Known> people;
  std::vector<Done> done;
  /** Who finishes making something in this tick, and how many benches they had, and what to dig with */
  struct Maker {
    std::uint32_t who;
    std::uint32_t benches;
    core::Tool had;
  };
  std::vector<Maker> makers;
  /** Who finishes making torches or putting one up in this tick, and how many they had */
  struct Lighter {
    std::uint32_t who;
    std::uint32_t had;
  };
  std::vector<Lighter> lighting;
  /** Who finishes eating in this tick, what, and how hungry they were */
  struct Eater {
    std::uint32_t who;
    std::uint8_t way;
    std::uint32_t had;
  };
  std::vector<Eater> eating;
  Counts counts;

  static std::uint32_t hunger(const core::Sim& sim, const core::Person& person) {
    return person.levels.of(core::Need::hunger, sim.now());
  }
  template <typename Kind> static std::size_t index(Kind kind) { return static_cast<std::size_t>(kind); }
};

struct Result {
  Watcher::Counts counts;
  /** What each tick took, from the first */
  std::vector<double> milliseconds;
  std::uint64_t hauled = 0;
  /** How many trees are standing at the end, near enough to the chest to go to */
  std::uint64_t trees = 0;
  /** And how many fruit lie on the ground there, and are in the chest */
  std::uint64_t lying = 0;
  std::uint64_t stored = 0;
  std::uint64_t beds = 0;
  /** The first tick with a bed for everyone, or 0 */
  std::uint64_t housed = 0;
  /** Tiles and ladders that someone put down above ground, near the chest, and that aren't part of anything
   */
  std::uint64_t strays = 0;
  std::uint64_t hash = 0;
};

inline std::uint64_t straysIn(core::Sim& sim, std::int32_t near) {
  auto& land = sim.land();
  const auto [left, top] = sim.chestAt();
  std::uint64_t strays = 0;
  for (auto x = left - near; x <= left + near; ++x) {
    for (auto y = top - near; y <= top + near; ++y) {
      const auto what = land.front(x, y);
      if (what != core::Tile::ladder && (!core::kind(what).solid || what == core::Tile::trunk)) continue;
      if (land.changedBy(x, y) == 0 || land.back(x, y) != core::Tile::air) continue;
      const bool isPart = std::ranges::any_of(
          sim.goals(), [&](const core::Shared& each) { return each.goal.covers({x, y}); });
      strays += isPart ? 0 : 1;
    }
  }
  return strays;
}

/** Takes the same words as a run */
inline std::optional<Result> make(std::span<const std::string_view> words) {
  std::uint64_t seed = 0, ticks = 0;
  if (words.size() < 3 || !replay::read(words[1], seed) || !replay::read(words[2], ticks) || ticks < 2)
    return std::nullopt;
  core::Sim sim(seed);
  if (!replay::give(sim, words.subspan(3))) return std::nullopt;
  Watcher watcher;
  Result result;
  while (sim.now() < ticks) {
    watcher.before(sim);
    const auto start = std::chrono::steady_clock::now();
    sim.tick();
    const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - start;
    result.milliseconds.push_back(took.count());
    watcher.after(sim);
    if (result.housed != 0 || sim.now() % core::ticksPerSecond != 0) continue;
    const auto now = sim.society();
    if (now.beds >= now.people) result.housed = sim.now();
  }
  result.beds = sim.land().all(core::Tile::bed).size();
  result.counts = watcher.soFar();
  result.hauled = sim.chest().total();
  result.stored = sim.chest().count(core::Tile::fruit);
  result.hash = sim.hash();
  constexpr std::int32_t near = 160;
  result.strays = straysIn(sim, near);
  for (auto x = sim.chestAt().x - near; x <= sim.chestAt().x + near; ++x)
    result.trees += sim.treeIn(x) ? 1 : 0;
  const auto first = core::World::placeOf(sim.chestAt().x - near, sim.chestAt().y - near);
  const auto last = core::World::placeOf(sim.chestAt().x + near, sim.chestAt().y + near);
  for (auto y = first.y; y <= last.y; ++y) {
    for (auto x = first.x; x <= last.x; ++x) {
      for (const auto& pile : sim.land().chunk({x, y}).piles) result.lying += pile.count;
    }
  }
  return result;
}

/** A name and a number to a line, which core/report.ts makes a table of */
inline void print(const Result& result) {
  const auto& counts = result.counts;
  constexpr std::array<std::string_view, 6> errands{"nothing", "work", "home", "back", "wood", "rest"};
  constexpr std::array<std::string_view, 7> doings{"waiting",  "moving",   "digging", "placing",
                                                   "crafting", "sleeping", "eating"};
  for (std::size_t errand = 0; errand < errands.size(); ++errand) {
    for (std::size_t doing = 0; doing < doings.size(); ++doing)
      std::println("{}-{} {}", errands.at(errand), doings.at(doing), counts.spent.at(errand).at(doing));
  }
  std::println("dug {}\ndug-home {}\nlost {}", counts.dug, counts.dugHome, counts.lost);
  std::println("placed {}\nplaced-home {}", counts.placed, counts.placedHome);
  std::println("trips {}\narrived {}\nopen {}\nmended {}", counts.trips, counts.arrived, counts.open,
               counts.mended);
  std::println("dug-on-trips {}\nplaced-on-trips {}", counts.dugOnTrips, counts.placedOnTrips);
  std::println("tools {}\nbenches {}", counts.tools, counts.benches);
  std::println("planted {}\neaten {}\nfamished {}", counts.planted, counts.eaten, counts.famished);
  std::println("brought {}\nbrought-down {}\nstored {}", counts.brought, counts.broughtDown, result.stored);
  std::println("died {}\nfirst-died {}", counts.died, counts.firstDied);
  std::println("slowed {}\ntrees {}\nlying {}", counts.slowed, result.trees, result.lying);
  std::println("hauled {}", result.hauled);
  std::println("beds {}\nhoused {}\nstrays {}", result.beds, result.housed, result.strays);
  // Not the first, when they all arrive and the land around them is made
  const auto each = std::span(result.milliseconds).subspan(1);
  std::println("average-ms {:.5f}",
               std::accumulate(each.begin(), each.end(), 0.0) / static_cast<double>(each.size()));
  std::println("worst-ms {:.5f}", *std::ranges::max_element(each));
  std::println("hash {:016x}", result.hash);
}

}
