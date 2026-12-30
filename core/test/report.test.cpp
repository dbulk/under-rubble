#include <doctest/doctest.h>

#include "bench.hpp"
#include "replay.hpp"
#include "report.hpp"

#include <array>
#include <cstdint>
#include <numeric>
#include <string_view>

using core::Order;
using core::Sim;
using core::Tile;
using Kind = core::Order::Kind;

namespace {

void run(Sim& sim, report::Watcher& watcher) {
  watcher.before(sim);
  sim.tick();
  watcher.after(sim);
}

}

TEST_CASE("a report counts a trip home by an open way") {
  Sim sim(1);
  const auto top = core::surface(1, 6);
  for (std::uint32_t i = 0; i < core::personSlots; ++i) sim.order({1, 1, Kind::give, {}, Tile::earth});
  sim.order({1, 1, Kind::dig, {6, top}});
  report::Watcher watcher;
  while (sim.now() < 2000) run(sim, watcher); // as they pick up food first
  REQUIRE(sim.person(1)->jobs.empty());
  const auto& counts = watcher.soFar();
  CHECK(counts.trips == 1);
  CHECK(counts.arrived == 1);
  CHECK(counts.open == 1);
  CHECK(counts.mended == 0);
  CHECK(counts.dug == 1);
  CHECK(counts.dugHome == 0);
  CHECK(counts.lost == 0);
  CHECK(counts.placed == 0);
  CHECK(sim.chest().count(Tile::earth) == core::personSlots * core::mostInSlot);
}

TEST_CASE("a report accounts for every tile in a crowd, and for all of their time") {
  Sim sim(1);
  constexpr std::array<std::string_view, 1> crowd{"scatter:15:200:60"};
  REQUIRE(replay::give(sim, crowd));
  bench::Work work;
  report::Watcher watcher;
  while (sim.now() < 6000) {
    work.give(sim);
    run(sim, watcher);
  }
  const auto& counts = watcher.soFar();
  std::uint64_t carried = 0;
  std::uint32_t people = 0;
  while (const auto* person = sim.person(people + 1)) {
    ++people;
    carried +=
        person->carried.total() - person->carried.count(Tile::fruit) - person->carried.count(Tile::grain);
  }
  CHECK(people == 16);
  CHECK(counts.trips > 0);
  CHECK(counts.trips >= counts.arrived);
  CHECK(counts.arrived >= counts.open + counts.mended);
  CHECK(counts.dugHome >= counts.lost); // as they only dig what they've no room for on the way home
  CHECK(counts.dugHome >= counts.dugOnTrips);
  CHECK(counts.lost > 0);
  CHECK(counts.placed > 0);
  CHECK(counts.tools > 0);
  CHECK(counts.dug + counts.torches - counts.lights - counts.lost - counts.placed - counts.used ==
        carried + sim.chest().total() - sim.chest().count(Tile::fruit) - sim.chest().count(Tile::grain));
  CHECK(counts.planted > 0);
  CHECK(counts.eaten > 0);
  CHECK(counts.famished == 0); // as there's enough around them for that long

  std::uint64_t spent = 0;
  for (const auto& each : counts.spent) spent = std::accumulate(each.begin(), each.end(), spent);
  CHECK(spent <= people * sim.now());
  constexpr std::uint64_t start = 40; // as they all begin in the first second
  CHECK(spent > people * (sim.now() - start));
}
