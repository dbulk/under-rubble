#include <doctest/doctest.h>

#include "light.hpp"
#include "sim.hpp"

#include <cstdint>
#include <span>

using core::Point;
using core::Sim;
using core::Tile;
using Kind = core::Order::Kind;

namespace {

constexpr std::int32_t deep = 200; // below the chest

/** A level tunnel far down in solid stone, with the first miner at its left end. Returns where they are. */
Point bury(Sim& sim, std::int32_t wide) {
  const Point at{sim.chestAt().x, sim.chestAt().y + deep};
  for (auto y = at.y - 20; y <= at.y + 20; ++y) {
    for (auto x = at.x - 20; x <= at.x + 60; ++x) {
      const bool open = y == at.y && x >= at.x && x < at.x + wide;
      sim.land().set(x, y, open ? Tile::air : Tile::stone, 99);
      sim.land().setBack(x, y, Tile::stone, 99);
    }
  }
  CHECK(sim.order({1, 0, Kind::join, at}));
  for (const auto what : {Tile::trunk, Tile::stone, Tile::fruit})
    CHECK(sim.order({1, 2, Kind::give, {}, what})); // for pickaxes, and so that they stay down there
  sim.tick();
  return at;
}

void give(Sim& sim, Tile what) { CHECK(sim.order({sim.now() + 1, 2, Kind::give, {}, what})); }
void clear(Sim& sim, Point at, core::Size size) {
  CHECK(sim.order({sim.now() + 1, 2, Kind::clear, at, Tile::air, size}));
}
void addTorch(Sim& sim, Point at) { sim.land().put({.what = Tile::torch, .x = at.x, .y = at.y, .by = 99}); }
std::size_t torches(const Sim& sim) { return sim.land().all(Tile::torch).size(); }

/** Until they've nothing left to do. Returns how many ticks it took. */
std::uint64_t settle(Sim& sim) {
  const auto from = sim.now();
  sim.tick();
  for (int i = 0; i < 20000 && !sim.person(2)->jobs.empty(); ++i) {
    if (i % 5000 == 4999) give(sim, Tile::fruit); // or they'd go up for some
    sim.tick();
  }
  REQUIRE(sim.person(2)->jobs.empty());
  return sim.now() - from;
}

}

TEST_CASE("it's lit under the sky and near a torch, and dark deep in a tunnel") {
  Sim sim(1);
  CHECK(core::isLit(sim.land(), sim.chestAt()));
  const auto [x, y] = bury(sim, 30);
  CHECK(!core::isLit(sim.land(), {x, y}));
  addTorch(sim, {x + core::lightReach, y});
  CHECK(core::isLit(sim.land(), {x, y}));
  CHECK(core::isLit(sim.land(), {x + 2 * core::lightReach, y}));
  CHECK(!core::isLit(sim.land(), {x + 2 * core::lightReach + 1, y}));
}

TEST_CASE("light doesn't go through what's solid") {
  Sim sim(1);
  const auto [x, y] = bury(sim, 10);
  addTorch(sim, {x + 4, y});
  sim.land().set(x + 2, y, Tile::planks, 99);
  CHECK(!core::isLit(sim.land(), {x, y}));
  sim.land().set(x + 2, y, Tile::ladder, 99);
  CHECK(core::isLit(sim.land(), {x, y}));
}

TEST_CASE("digging takes longer in the dark") {
  Sim dark(1), lit(1);
  const auto at = bury(dark, 1);
  bury(lit, 1);
  for (auto* sim : {&dark, &lit}) sim->land().set(at.x + 1, at.y, Tile::planks, 99); // which takes no pickaxe
  addTorch(lit, at);
  for (auto* sim : {&dark, &lit}) {
    CHECK(sim->order({sim->now() + 1, 2, Kind::dig, {at.x + 1, at.y}}));
    sim->tick();
  }
  const auto takes = [](const Sim& sim) { return sim.person(2)->end - sim.person(2)->start; };
  CHECK(takes(dark) * 100 == takes(lit) * (100 + core::darkness));
}

TEST_CASE("they light a long job if they've a torch, or can make one, and it's sooner done") {
  Sim without(1), with(1), making(1);
  for (auto* sim : {&without, &with, &making}) {
    const auto at = bury(*sim, 1);
    clear(*sim, {at.x + 1, at.y}, {6, 1});
  }
  give(with, Tile::torch);
  give(making, Tile::coal);
  const auto slow = settle(without);
  CHECK(settle(with) < slow);
  settle(making);
  CHECK(torches(without) == 0);
  CHECK(torches(with) == 1);
  CHECK(torches(making) == 1);
  CHECK(making.person(2)->carried.count(Tile::torch) == 3);
}

TEST_CASE("they don't light a few tiles of earth, or a place that's lit") {
  Sim small(1), lit(1);
  const auto at = bury(small, 1);
  for (auto x = at.x + 1; x <= at.x + 4; ++x) small.land().set(x, at.y, Tile::earth, 99);
  give(small, Tile::torch);
  clear(small, {at.x + 1, at.y}, {4, 1});
  settle(small);
  CHECK(torches(small) == 0);
  bury(lit, 1);
  addTorch(lit, at);
  give(lit, Tile::torch);
  clear(lit, {at.x + 1, at.y}, {5, 1});
  settle(lit);
  CHECK(torches(lit) == 1);
}

TEST_CASE("a long tunnel gets torches all along it, and carries on from a save at any tick") {
  Sim sim(1);
  const auto at = bury(sim, 1);
  give(sim, Tile::torch);
  clear(sim, {at.x + 1, at.y}, {30, 1});
  for (int i = 0; i < 60; ++i) {
    for (int j = 0; j < 7; ++j) sim.tick();
    auto loaded = Sim::load(sim.save());
    REQUIRE(loaded.has_value());
    if (!loaded) return;
    for (int j = 0; j < 20; ++j) {
      sim.tick();
      loaded->tick();
    }
    CHECK(sim.hash() == loaded->hash());
  }
  settle(sim);
  CHECK(torches(sim) >= 2);
  CHECK(torches(sim) <= 6);
}
