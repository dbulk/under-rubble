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
  // Making a pickaxe or planting is part of what they were about, which is behind it and its way back
  const auto& first = person.jobs.front();
  const bool plants = first.kind == core::Job::Kind::place && first.part == core::Job::Part::need;
  const bool aside = (first.kind == core::Job::Kind::craft || plants) && person.jobs.size() > 2;
  const auto& job = person.jobs.at(aside ? 2 : 0);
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
     * waiting for someone, or having just given up on something. */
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
    /** Saplings that came with a tree or with the earth they were in, and that there was room for */
    std::uint64_t saplings = 0;
    std::uint64_t planted = 0;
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
        makers.push_back({.who = number, .benches = person->carried.count(core::Tile::bench)});
      const bool changes = person->doing == Doing::digging || person->doing == Doing::placing;
      if (!changes || person->end != sim.now() + 1) continue;
      const auto what = sim.land().front(person->to.x, person->to.y);
      // Cutting a tree brings down all of it that's above
      std::uint32_t tiles = core::kept(what) || person->doing == Doing::placing ? 1 : 0;
      while (what == core::Tile::trunk &&
             sim.land().front(person->to.x, person->to.y - static_cast<std::int32_t>(tiles)) == what)
        ++tiles;
      auto bag = person->carried;
      const auto lost = bag.add(what, tiles);
      std::uint32_t saplings = 0;
      if (what == core::Tile::trunk && person->doing == Doing::digging) {
        const auto [x, foot] = person->to;
        const auto top = foot - static_cast<std::int32_t>(tiles) + 1;
        const bool leafy = std::ranges::any_of(core::crown, [&](const core::Leaf& leaf) {
          return core::leafy(sim.land().front(x + leaf.across, top + leaf.down));
        });
        if (leafy) {
          saplings = core::saplingsFrom(sim.land().from(), x, top, static_cast<std::uint32_t>(sim.now() + 1));
          saplings -= bag.add(core::Tile::sapling, saplings);
        }
      }
      const core::Point over{person->to.x, person->to.y - 1};
      if (person->doing == Doing::digging && core::kind(what).solid &&
          sim.land().front(over.x, over.y) == core::Tile::sapling)
        saplings = 1 - bag.add(core::Tile::sapling, 1);
      done.push_back({.who = number,
                      .at = person->to,
                      .was = what,
                      .digging = person->doing == Doing::digging,
                      .tiles = tiles,
                      .lost = lost,
                      .saplings = saplings});
    }
  }

  void after(core::Sim& sim) {
    std::vector<core::Point> changed;
    for (const auto& [who, at, was, digging, tiles, lost, saplings] : done) {
      if (digging && tiles == 0) continue; // it was gone already, and someone may be planting there
      // Someone else may have got there first, or it couldn't be done any more
      if (sim.land().front(at.x, at.y) == was || std::ranges::contains(changed, at)) continue;
      changed.push_back(at);
      auto& known = people[who - 1];
      const bool home = known.errand == Errand::home;
      (digging ? counts.dug : counts.placed) += digging ? tiles : 1;
      if (digging) counts.lost += lost;
      counts.saplings += saplings;
      if (!digging && sim.land().front(at.x, at.y) == core::Tile::sapling) ++counts.planted;
      if (!home) continue;
      (digging ? counts.dugHome : counts.placedHome) += digging ? tiles : 1;
      (digging ? known.dug : known.placed) += digging ? tiles : 1;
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
    for (const auto& [who, benches] : makers) {
      const auto& bag = sim.person(who)->carried;
      if (bag.count(core::Tile::bench) > benches) {
        ++counts.benches;
        counts.used += core::woodInBench - 1; // as they carry the bench itself
        continue;
      }
      if (bag.tool() == core::Tool::hands) continue;
      ++counts.tools;
      counts.used += core::woodInTool + core::headInTool;
    }
    for (std::uint32_t number = 1; const auto* person = sim.person(number); ++number) {
      if (number > people.size()) people.emplace_back();
      auto& known = people[number - 1];
      const auto errand = errandOf(*person);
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
    /** How many come with it that they've room for */
    std::uint32_t saplings;
  };
  std::vector<Known> people;
  std::vector<Done> done;
  /** Who finishes making something in this tick, and how many benches they had */
  struct Maker {
    std::uint32_t who;
    std::uint32_t benches;
  };
  std::vector<Maker> makers;
  /** Who finishes making torches or putting one up in this tick, and how many they had */
  struct Lighter {
    std::uint32_t who;
    std::uint32_t had;
  };
  std::vector<Lighter> lighting;
  Counts counts;

  template <typename Kind> static std::size_t index(Kind kind) { return static_cast<std::size_t>(kind); }
};

struct Result {
  Watcher::Counts counts;
  /** What each tick took, from the first */
  std::vector<double> milliseconds;
  std::uint64_t hauled = 0;
  /** How many trees are standing at the end, near enough to the chest to go to */
  std::uint64_t trees = 0;
  std::uint64_t hash = 0;
};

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
  }
  result.counts = watcher.soFar();
  result.hauled = sim.chest().total();
  result.hash = sim.hash();
  constexpr std::int32_t near = 160;
  for (auto x = sim.chestAt().x - near; x <= sim.chestAt().x + near; ++x)
    result.trees += sim.treeIn(x) ? 1 : 0;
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
  std::println("tools {}\nbenches {}\nsaplings {}", counts.tools, counts.benches, counts.saplings);
  std::println("planted {}\ntrees {}", counts.planted, result.trees);
  std::println("hauled {}", result.hauled);
  // Not the first, when they all arrive and the land around them is made
  const auto each = std::span(result.milliseconds).subspan(1);
  std::println("average-ms {:.5f}",
               std::accumulate(each.begin(), each.end(), 0.0) / static_cast<double>(each.size()));
  std::println("worst-ms {:.5f}", *std::ranges::max_element(each));
  std::println("hash {:016x}", result.hash);
}

}
