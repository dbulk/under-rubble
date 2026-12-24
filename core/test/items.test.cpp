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

TEST_CASE("moving to a fuller one keeps what doesn't fit") {
  Inventory from(3), to(1);
  from.add(Tile::earth, 5);
  from.add(Tile::coal, 7);
  to.add(Tile::coal, core::mostInSlot - 2);
  from.moveTo(to);
  CHECK(to.total() == core::mostInSlot);
  REQUIRE(from.stacks().size() == 2);
  CHECK(from.total() == 10);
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

TEST_CASE("what's dug is carried, and unloaded at a chest") {
  Sim sim(1);
  const auto ground = [](std::int32_t x) { return Point{x, core::surface(1, x)}; };
  const Point chest{30, ground(30).y - 1};
  const auto run = [&sim](int ticks) {
    for (int i = 0; i < ticks; ++i) sim.tick();
  };
  sim.order({1, 0, Kind::chest, chest});
  sim.order({1, 0, Kind::chest, ground(8)}); // in solid ground, so there's none
  sim.order({1, 1, Kind::dig, ground(3)});
  sim.order({1, 1, Kind::dig, ground(10)});
  run(120);
  CHECK(sim.allChests().size() == 1);
  const auto carried = sim.person(1)->carried.total();
  CHECK(carried >= 2); // and anything that was in the way
  sim.order({sim.now() + 1, 1, Kind::unload, ground(8)});
  sim.order({sim.now() + 1, 1, Kind::unload, chest});
  run(200);
  CHECK(sim.person(1)->jobs.empty());
  CHECK(sim.person(1)->carried.total() == 0);
  CHECK(sim.allChests().at(chest).total() == carried);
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
