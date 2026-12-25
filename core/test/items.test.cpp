#include <doctest/doctest.h>

#include "generate.hpp"
#include "items.hpp"
#include "sim.hpp"

using core::Inventory;
using core::Point;
using core::Sim;
using core::Tile;
using Kind = core::Order::Kind;

TEST_CASE("slots fill up one kind at a time, and what doesn't fit is handed back") {
  Inventory bag(2);
  CHECK(bag.add(Tile::earth, core::mostInSlot + 1) == 0);
  CHECK(bag.stacks().size() == 2);
  CHECK(bag.hasRoom(Tile::earth));
  CHECK_FALSE(bag.hasRoom(Tile::coal));
  CHECK(bag.add(Tile::coal, 3) == 3);
  CHECK(bag.add(Tile::earth, core::mostInSlot) == 1);
  CHECK(bag.total() == 2 * core::mostInSlot);
}

TEST_CASE("the chest takes everything, however much it has") {
  core::Hoard hoard;
  hoard.add(Tile::coal, 5'000'000'000);
  Inventory from(3);
  from.add(Tile::earth, 5);
  from.add(Tile::coal, 7);
  hoard.takeAll(from);
  CHECK(from.total() == 0);
  CHECK(hoard.count(Tile::earth) == 5);
  CHECK(hoard.count(Tile::coal) == 5'000'000'007);
  CHECK(hoard.total() == 5'000'000'012);
}

TEST_CASE("one is taken out at a time, and a slot that's empty can be used again") {
  Inventory bag(2);
  bag.add(Tile::earth, core::mostInSlot + 1);
  bag.remove(Tile::coal); // there's none
  CHECK(bag.total() == core::mostInSlot + 1);
  bag.remove(Tile::earth);
  CHECK(bag.stacks().size() == 1);
  CHECK(bag.hasRoom(Tile::coal));
  bag.remove(Tile::earth);
  CHECK(bag.total() == core::mostInSlot - 1);
  CHECK(bag.has(Tile::earth));
  CHECK_FALSE(bag.has(Tile::coal));
}

TEST_CASE("a pickaxe takes up a slot until it breaks, and can't be made without one") {
  Inventory bag(3);
  bag.add(Tile::trunk, core::woodInTool + 1);
  bag.add(Tile::stone, core::headInTool + 1);
  bag.add(Tile::earth, 1);
  CHECK(bag.best() == core::Tool::stone);
  CHECK_FALSE(bag.canMake());
  CHECK_FALSE(bag.make());
  CHECK(bag.total() == core::woodInTool + core::headInTool + 3); // nothing was used up
  bag.remove(Tile::stone);                                       // so that making it empties a slot
  CHECK(bag.canMake());
  CHECK(bag.make());
  CHECK(bag.tool() == core::Tool::stone);
  CHECK(bag.total() == 2);
  CHECK(bag.emptySlots() == 0);
  CHECK_FALSE(bag.hasRoom(Tile::coal));
  CHECK(bag.add(Tile::coal, 1) == 1);
  while (bag.uses() > 1) bag.wear();
  CHECK(bag.emptySlots() == 0);
  bag.wear();
  CHECK(bag.tool() == core::Tool::hands);
  CHECK(bag.emptySlots() == 1);
}

TEST_CASE("what's dug is carried, and unloaded at a chest") {
  Sim sim(1);
  const auto ground = [](std::int32_t x) { return Point{x, core::surface(1, x)}; };
  const auto run = [&sim](int ticks) {
    for (int i = 0; i < ticks; ++i) sim.tick();
  };
  sim.order({1, 1, Kind::dig, ground(3)});
  sim.order({1, 1, Kind::dig, ground(10)});
  run(120);
  const auto carried = sim.person(1)->carried.total();
  CHECK(carried >= 2);             // and anything that was in the way
  CHECK(sim.chest().total() == 0); // as they don't go by themselves until they're full
  sim.order({sim.now() + 1, 1, Kind::unload, {}});
  run(200);
  CHECK(sim.person(1)->jobs.empty());
  CHECK(sim.person(1)->carried.total() == 0);
  CHECK(sim.chest().total() == carried);
}

TEST_CASE("only one of two people digging the same tile gets it") {
  Sim sim(1);
  const Point target{0, core::surface(1, 0)};
  sim.order({1, 0, Kind::join, {0, target.y - 1}});
  sim.order({1, 1, Kind::dig, target});
  sim.order({1, 2, Kind::dig, target});
  for (int i = 0; i < 30; ++i) sim.tick();
  CHECK(sim.person(1)->carried.total() + sim.person(2)->carried.total() == 1);
}
