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
  CHECK(bag.best(false) == core::Tool::stone);
  CHECK_FALSE(bag.canMake(false));
  CHECK_FALSE(bag.make(false));
  CHECK(bag.total() == core::woodInTool + core::headInTool + 3); // nothing was used up
  bag.remove(Tile::stone);                                       // so that making it empties a slot
  CHECK(bag.canMake(false));
  CHECK(bag.make(false));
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

TEST_CASE("copper needs a workbench, which is made of wood") {
  Inventory bag(core::personSlots);
  bag.add(Tile::trunk, core::woodInBench - 1);
  const auto& bench = *core::recipeFor(Tile::bench);
  CHECK_FALSE(bag.make(bench));
  CHECK(bag.count(Tile::trunk) == core::woodInBench - 1);
  bag.add(Tile::trunk, 1 + core::woodInTool);
  CHECK(bag.make(bench));
  CHECK(bag.count(Tile::bench) == 1);
  CHECK(bag.count(Tile::trunk) == core::woodInTool);
  bag.add(Tile::copper, core::headInTool);
  CHECK(bag.best(false) == core::Tool::hands);
  CHECK_FALSE(bag.canMake(false));
  CHECK(bag.make(true));
  CHECK(bag.tool() == core::Tool::copper);
}

TEST_CASE("a recipe uses what it needs, and changes nothing without enough or with no room") {
  for (const auto& recipe : core::recipes) {
    CAPTURE(core::kind(recipe.makes).name);
    for (const auto& lacking : recipe.from) { // one too few of each part in turn
      if (lacking.needs == 0) continue;
      Inventory bag(core::personSlots);
      for (const auto& [what, needs] : recipe.from) bag.add(what, needs);
      bag.remove(lacking.what);
      const auto had = bag.total();
      CHECK_FALSE(bag.make(recipe));
      CHECK(bag.total() == had);
      bag.add(lacking.what, 2);
      CHECK(bag.make(recipe));
      CHECK(bag.count(lacking.what) == 1);
      CHECK(bag.count(recipe.makes) == recipe.count);
      CHECK(bag.total() == recipe.count + 1);
    }
  }
  const auto& ladder = *core::recipeFor(Tile::ladder);
  const auto wood = ladder.from[0].needs;
  Inventory full(1);
  full.add(Tile::trunk, wood + 1);
  CHECK_FALSE(full.make(ladder));
  CHECK(full.count(Tile::trunk) == wood + 1);
  full.remove(Tile::trunk); // so that making them empties the slot
  CHECK(full.make(ladder));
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
