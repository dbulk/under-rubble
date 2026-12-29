#include <doctest/doctest.h>

#include "generate.hpp"
#include "paths.hpp"
#include "trees.hpp"
#include "world.hpp"

#include <array>
#include <limits>

using core::Tile;
using core::World;

TEST_CASE("chunks meet without a seam: one big piece is the same as many small ones") {
  constexpr std::int32_t wide = 160, tall = 160;
  for (const auto top : {-96, 2720, core::bottom - 100}) {
    const auto land = core::generate(7, -70, top, wide, tall);
    World world(7);
    int wrong = 0;
    for (std::int32_t y = 0; y < tall; ++y) {
      for (std::int32_t x = 0; x < wide; ++x) {
        const auto at = static_cast<std::size_t>(y) * wide + static_cast<std::size_t>(x);
        if (land.front[at] != world.front(x - 70, y + top) || land.back[at] != world.back(x - 70, y + top))
          ++wrong;
      }
    }
    CHECK(wrong == 0);
  }
}

TEST_CASE("it has sky, ground, everything there is to find, and a bottom") {
  World world(3);
  std::array<int, core::kinds.size()> found{};
  for (std::int32_t x = -200; x < 200; ++x) {
    const auto ground = core::surface(3, x);
    CHECK(world.front(x, ground) == Tile::earth);
    CHECK(world.back(x, ground - 1) == Tile::air);
    CHECK(world.back(x, ground) != Tile::air);
    CHECK(world.front(x, core::bottom) == Tile::bedrock);
    CHECK(world.front(x, core::bottom - 1) != Tile::bedrock);
    for (auto y = -80; y < core::bottom; y += 3) ++found.at(static_cast<std::size_t>(world.front(x, y)));
  }
  for (std::size_t tile = 0; tile < static_cast<std::size_t>(Tile::bedrock); ++tile) {
    CAPTURE(core::kinds.at(tile).name);
    CHECK(found.at(tile) > 0);
  }
}

TEST_CASE("every tree has its own crown, all of it above the ground") {
  World world(4);
  int trees = 0;
  for (std::int32_t x = -300; x < 300; ++x) {
    auto top = core::surface(4, x);
    while (world.front(x, top - 1) == Tile::trunk) --top;
    if (top == core::surface(4, x)) continue;
    ++trees;
    for (const auto& leaf : core::crown) {
      const auto across = x + leaf.across, down = top + leaf.down;
      const bool fruit = leaf.across == core::fruiting.across && leaf.down == core::fruiting.down;
      if (down < core::surface(4, across))
        CHECK(world.front(across, down) == (fruit ? Tile::fruit : Tile::leaves));
    }
  }
  CHECK(trees > 60);
}

TEST_CASE("fruit lies under every tree that has some, wherever the chunks meet") {
  World world(4);
  std::uint32_t ripe = 0, lying = 0;
  for (std::int32_t x = -300; x < 300; ++x) {
    const auto ground = core::surface(4, x);
    for (auto y = ground - 12; y < ground; ++y) {
      if (world.front(x, y) != Tile::fruit) continue;
      ++ripe;
      CHECK(world.lying(x, ground - 1, Tile::fruit) == core::mostUnder);
      CHECK(world.rowUnder(x, y) == ground - 1);
    }
    lying += world.lying(x, ground - 1, Tile::fruit);
  }
  CHECK(ripe > 60);
  CHECK(lying == ripe * core::mostUnder);
}

TEST_CASE("loose things fall when what's under them goes, pile up, and are never built in") {
  World world(1);
  const auto top = core::surface(1, 5);
  const auto on = [&](std::int32_t y, Tile what) { return world.lying(5, y, what); };
  world.pickUp(5, top - 1, Tile::fruit, 99); // if there's a tree
  CHECK(world.let(5, top - 9, Tile::fruit, 2) == top - 1);
  CHECK(world.let(5, top, Tile::fruit, 1) == top - 1); // let go of inside the ground, they're on it
  CHECK(world.let(5, top - 1, Tile::coal, 4) == top - 1);
  CHECK(on(top - 1, Tile::fruit) == 3);
  CHECK(world.pickUp(5, top - 1, Tile::fruit, 1) == 1);
  CHECK(world.pickUp(5, top - 1, Tile::iron, 1) == 0);
  world.set(5, top, Tile::ladder, 1); // which they fall through
  world.set(5, top + 1, Tile::air, 1);
  CHECK(on(top - 1, Tile::fruit) == 0);
  CHECK(on(top + 1, Tile::fruit) == 2);
  CHECK(on(top + 1, Tile::coal) == 4);
  world.set(5, top, Tile::hatch, 1); // and they lie on a hatch
  CHECK(world.let(5, top - 3, Tile::fruit, 1) == top - 1);
  world.set(5, top + 1, Tile::stone, 1); // up past the hatch, as there's no room between
  CHECK(on(top + 1, Tile::coal) == 0);
  CHECK(on(top - 1, Tile::fruit) == 3);
  CHECK(on(top - 1, Tile::coal) == 4);
  CHECK(world.pickUp(5, top - 1, Tile::fruit, 99) == 3);
  CHECK(on(top - 1, Tile::fruit) == 0);
}

TEST_CASE("what lies loose is part of the land: it's hashed, kept, and seen without making it") {
  World world(1), other(1);
  std::int32_t x = 0;
  while (world.lying(x, core::surface(1, x) - 1, Tile::fruit) == 0) ++x;
  const auto y = core::surface(1, x) - 1;
  const auto place = World::placeOf(x, y);
  const auto untouched = world.hash();
  const auto count = [&](const World& in) {
    std::uint32_t sum = 0;
    for (const auto& pile : in.piles(place)) sum += pile.x == x && pile.y == y ? pile.count : 0;
    return sum;
  };
  CHECK(count(other) == core::mostUnder);
  CHECK(other.held() == 0);
  world.pickUp(x, y, Tile::fruit, 1);
  CHECK(world.changes(place) == 1);
  CHECK(world.hash() != untouched);
  world.forget();
  world.forget();
  CHECK(count(world) == core::mostUnder - 1);
}

TEST_CASE("looking around changes nothing, and what's forgotten comes back the same") {
  World world(1);
  const auto untouched = world.hash();
  const auto land = world.landHash({-2, -2}, 5, 5);
  CHECK(world.held() == 25);
  CHECK(world.hash() == untouched);
  world.forget();
  CHECK(world.held() == 25); // as they've only just been looked at
  world.chunk({0, 0});
  world.forget();
  CHECK(world.held() == 1);
  world.forget();
  CHECK(world.held() == 0);
  CHECK(world.landHash({-2, -2}, 5, 5) == land);
}

TEST_CASE("looking keeps nothing, and sees what's there, changed or not") {
  World world(1);
  std::array<Tile, 2 * core::chunkTiles> seen{};
  const auto y = core::surface(1, 8);
  const auto place = World::placeOf(8, y);
  const auto at = static_cast<std::size_t>(y - place.y * core::chunkSize) * core::chunkSize + 8;
  world.look(place, seen);
  CHECK(world.changes(place) == 0);
  CHECK(world.held() == 0);
  CHECK(seen.at(at) == world.front(8, y));
  CHECK(seen.at(core::chunkTiles + at) == world.back(8, y));
  REQUIRE(world.lying(8, y - 1, Tile::fruit) == 0); // which would fall, and be a change too
  world.set(8, y, Tile::air, 1);
  CHECK(world.changes(place) == 1);
  world.look(place, seen);
  CHECK(seen.at(at) == Tile::air);
}

TEST_CASE("a change is kept, with who made it") {
  World world(1);
  const auto y = core::surface(1, -1);
  world.set(-1, y, Tile::earth, 2); // as it was already
  CHECK(world.changedBy(-1, y) == 0);
  const auto untouched = world.hash();
  world.set(-1, y, Tile::air, 2);
  const auto dug = world.hash();
  CHECK(dug != untouched);
  world.forget();
  world.forget();
  CHECK(world.held() == 1);
  CHECK(world.front(-1, y) == Tile::air);
  CHECK(world.changedBy(-1, y) == 2);
  CHECK(world.changedBy(-2, y) == 0);
  world.chunk({40, 40});
  CHECK(world.hash() == dug);
  world.set(-1, y, Tile::earth, 3); // put back, which isn't the same as never dug
  CHECK(world.changedBy(-1, y) == 3);
  CHECK(world.hash() != untouched);
}

TEST_CASE("changes made in another order to different chunks hash the same") {
  World one(5), other(5);
  one.set(0, 200, Tile::trunk, 1);
  one.set(500, 200, Tile::trunk, 1);
  other.set(500, 200, Tile::trunk, 1);
  other.set(0, 200, Tile::trunk, 1);
  CHECK(one.hash() == other.hash());
}

TEST_CASE("the furthest numbers there are give bedrock, and the last land is still land") {
  World world(1);
  using Limits = std::numeric_limits<std::int32_t>;
  for (const auto far : {Limits::min(), Limits::max(), World::reach, -World::reach - 1}) {
    CHECK(world.front(far, 0) == Tile::bedrock);
    CHECK(world.front(0, far) == Tile::bedrock);
  }
  CHECK(world.front(World::reach - 1, -1000) == Tile::air);
  CHECK(world.front(-World::reach, -1000) == Tile::air);
  CHECK(world.front(0, -World::reach) == Tile::air);
}

TEST_CASE("a search comes out the same whatever was searched for before it") {
  core::World world(1);
  const auto above = [](std::int32_t x) { return core::Point{x, core::surface(1, x) - 1}; };
  const auto look = [&](core::Search& search, core::Point to) {
    return search.find(world, above(0), to, [to](core::Point at) { return at == to; });
  };
  core::Search used, fresh;
  CHECK_FALSE(look(used, {0, core::surface(1, 0) + 100}).has_value());
  CHECK(look(used, above(-60)).has_value());
  const auto way = look(used, above(80));
  CHECK(way.has_value());
  CHECK(way == look(fresh, above(80)));
}
