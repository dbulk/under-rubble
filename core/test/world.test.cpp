#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "generate.hpp"
#include "world.hpp"

#include <algorithm>
#include <fstream>
#include <limits>
#include <string>

using core::Tile;
using core::World;

TEST_CASE("land comes out as recorded, whatever order it's made in") {
  std::ifstream file(REPLAYS);
  std::string what;
  std::uint64_t seed = 0, hash = 0;
  std::int32_t x = 0, y = 0, wide = 0, tall = 0;
  int replays = 0;
  while (file >> what >> std::dec >> seed >> x >> y >> wide >> tall >> std::hex >> hash) {
    CAPTURE(seed);
    CAPTURE(x);
    CAPTURE(y);
    REQUIRE(what == "land");
    World forwards(seed), backwards(seed);
    CHECK(forwards.landHash({x, y}, wide, tall) == hash);
    for (auto column = wide - 1; column >= 0; --column) {
      for (auto row = tall - 1; row >= 0; --row) backwards.chunk({x + column, y + row});
    }
    CHECK(backwards.landHash({x, y}, wide, tall) == hash);
    ++replays;
  }
  CHECK(file.eof());
  CHECK(replays > 0);
}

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
  for (std::size_t tile = 0; tile + 1 < found.size(); ++tile) {
    CAPTURE(core::kinds.at(tile).name);
    CHECK(found.at(tile) > 0);
  }
}

TEST_CASE("looking around changes nothing, and what's forgotten comes back the same") {
  World world(1);
  const auto untouched = world.hash();
  const auto land = world.landHash({-2, -2}, 5, 5);
  CHECK(world.held() == 25);
  CHECK(world.hash() == untouched);
  world.forget();
  CHECK(world.held() == 0);
  CHECK(world.landHash({-2, -2}, 5, 5) == land);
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
