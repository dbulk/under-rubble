#include <doctest/doctest.h>

#include "bytes.hpp"
#include "generate.hpp"
#include "hash.hpp"
#include "random.hpp"
#include "sim.hpp"

#include <algorithm>
#include <span>
#include <utility>
#include <vector>

using core::Sim;
using Bytes = std::vector<std::uint8_t>;
using Kind = core::Order::Kind;

namespace {

constexpr std::size_t ending = 8; // the checksum

/** Part of the way through a dig, with more to do, and an order waiting */
Sim busy() {
  Sim sim(1);
  for (std::int32_t x = 1; x < 6; ++x) sim.order({1, 1, Kind::dig, {x, core::surface(1, x)}});
  sim.order({1, 1, Kind::clear, {7, core::surface(1, 7) + 1}, core::Tile::air, {4, 2}});
  sim.order({1, 1, Kind::walk, {40, core::surface(1, 40) - 1}});
  sim.order({2, 1, Kind::unload, {}});
  sim.order({400, 1, Kind::dig, {30, core::surface(1, 30)}});
  sim.order({400, 1, Kind::stop, {}});
  sim.order({400, 1, Kind::clear, {9, 30}, core::Tile::air, {3, 5}});
  while (sim.land().changedBy(3, core::surface(1, 3)) == 0) sim.tick();
  while (sim.person(1)->doing != core::Person::Doing::digging) sim.tick();
  return sim;
}

Sim load(const Bytes& save) {
  auto loaded = Sim::load(save);
  if (loaded) return std::move(*loaded);
  FAIL("refused");
  return Sim(0);
}

/** Makes the checksum right again, so that what's inside has to be checked too */
void seal(Bytes& save) {
  core::Hash hash;
  for (const auto byte : std::span(save).first(save.size() - ending)) hash.add(byte);
  core::Writer writer;
  writer.add(hash.value());
  std::ranges::copy(writer.bytes, save.end() - ending);
}

}

TEST_CASE("carrying on from a save, from any tick, is the same as never having stopped") {
  auto sim = busy();
  for (int i = 0; i < 500; ++i) {
    const auto save = sim.save();
    auto loaded = load(save);
    REQUIRE(loaded.hash() == sim.hash());
    REQUIRE(loaded.save() == save);
    sim.tick();
    loaded.tick();
    REQUIRE(loaded.hash() == sim.hash());
  }
}

TEST_CASE("the material of an order that's waiting is kept") {
  Sim plain(1), sim(1);
  plain.order({5, 1, Kind::walk, {}});
  sim.order({5, 1, Kind::walk, {}, core::Tile::coal});
  CHECK(sim.hash() != plain.hash());
  CHECK(load(sim.save()).hash() == sim.hash());
}

TEST_CASE("someone who's placing a tile, or waiting to, carries on from a save") {
  Sim sim(1);
  const auto top = [](std::int32_t x) { return core::surface(1, x); };
  sim.order({1, 1, Kind::dig, {1, top(1)}});
  sim.order({1, 1, Kind::place, {1, top(1)}, core::Tile::earth});
  sim.order({1, 1, Kind::dig, {-1, top(-1)}});
  sim.order({1, 1, Kind::place, {-1, top(-1)}, core::Tile::earth});
  sim.order({1, 0, Kind::join, {-1, top(-1) - 1}}); // who falls in, and is in the way
  int placing = 0, waiting = 0;
  for (int i = 0; i < 120; ++i) {
    sim.tick();
    const auto& person = *sim.person(1);
    if (person.doing == core::Person::Doing::placing) ++placing;
    if (person.doing == core::Person::Doing::nothing && person.waited > 0) ++waiting;
    auto loaded = load(sim.save());
    REQUIRE(loaded.hash() == sim.hash());
    loaded.tick();
    auto next = load(sim.save());
    next.tick();
    REQUIRE(loaded.hash() == next.hash());
  }
  CHECK(placing > 0);
  CHECK(waiting > 0);
}

TEST_CASE("someone on a trip to the chest, or on the way back, carries on from a save") {
  Sim sim(1);
  const auto start = sim.person(1)->at;
  for (std::int32_t y = 1; y <= 3; ++y) { // more than a bag holds
    for (std::int32_t x = 1; x <= 40; ++x)
      sim.order({1, 1, Kind::dig, {start.x + x, core::surface(1, x) + y}});
  }
  int there = 0, back = 0;
  for (int i = 0; i < 6000 && back < 20; ++i) {
    const auto& jobs = sim.person(1)->jobs;
    if (!jobs.empty() && jobs.front().part != core::Job::Part::work) {
      ++(jobs.front().kind == core::Job::Kind::unload ? there : back);
      auto loaded = load(sim.save());
      REQUIRE(loaded.hash() == sim.hash());
      loaded.tick();
      sim.tick();
      REQUIRE(loaded.hash() == sim.hash());
    } else {
      sim.tick();
    }
  }
  CHECK(there > 0);
  CHECK(back > 0);
  CHECK(sim.chest().total() > 0);
}

TEST_CASE("saving changes nothing, and land that has only been seen isn't saved") {
  auto sim = busy();
  const auto before = sim.hash();
  const auto save = sim.save();
  CHECK(sim.hash() == before);
  for (std::int32_t x = -20; x < 20; ++x) sim.land().chunk({x, 3});
  CHECK(sim.save() == save);
  CHECK(load(save).land().held() < 5);
}

TEST_CASE("a save in parts is the whole one, cut up, and loads the same") {
  const auto sim = busy();
  auto parts = sim.saveStart();
  const auto places = sim.land().changed();
  REQUIRE(!places.empty());
  auto oneShort = parts;
  for (const auto place : places) {
    oneShort = parts;
    const auto chunk = sim.saveChunk(place);
    parts.insert(parts.end(), chunk.begin(), chunk.end());
  }
  const auto save = sim.save();
  CHECK(std::ranges::equal(parts, std::span(save).first(save.size() - ending)));
  const auto loaded = Sim::loadParts(parts);
  REQUIRE(loaded.has_value());
  if (loaded) CHECK(loaded->hash() == sim.hash());
  CHECK_FALSE(Sim::loadParts(oneShort).has_value());
}

TEST_CASE("a save from another version is refused") {
  const auto save = busy().save();
  for (const std::size_t at : {4U, 8U}) { // of saves, and of the generator
    auto other = save;
    ++other[at];
    seal(other);
    CHECK_FALSE(Sim::load(other).has_value());
    --other[at];
    seal(other);
    CHECK(Sim::load(other).has_value());
  }
}

TEST_CASE("a save with any byte changed, cut short or added to is refused") {
  const auto save = busy().save();
  int taken = 0;
  for (std::size_t at = 0; at < save.size(); ++at) {
    auto changed = save;
    changed[at] ^= static_cast<std::uint8_t>(1U << (at % 8));
    if (Sim::load(changed)) ++taken;
    if (Sim::load(std::span(save).first(at))) ++taken;
  }
  auto longer = save;
  longer.push_back(0);
  if (Sim::load(longer)) ++taken;
  seal(longer);
  if (Sim::load(longer)) ++taken;
  CHECK(taken == 0);
}

TEST_CASE("a save that's wrong inside, but has the right checksum, is refused or can be played") {
  const auto save = busy().save();
  int refused = 0, played = 0;
  for (std::uint64_t i = 0; i < 6000; ++i) {
    auto changed = save;
    if (i % 4 == 0) { // cut short
      changed.resize(ending + core::mix(i) % (save.size() - ending));
    } else {
      // Half of them near the start, where the people are, as most of a save is land
      const auto within = i % 2 == 0 ? changed.size() - ending : 200;
      for (std::uint64_t each = 0; each < i % 3 + 1; ++each) {
        const auto rolled = core::mix(i * 8 + each + 1);
        const auto value = rolled >> 32;
        changed[rolled % within] = value % 3 == 0 ? 0xFF : static_cast<std::uint8_t>(value >> 8);
      }
    }
    seal(changed);
    auto loaded = Sim::load(changed);
    if (!loaded) {
      ++refused;
      continue;
    }
    ++played;
    for (int tick = 0; tick < 60; ++tick) loaded->tick();
    CHECK(Sim::load(loaded->save()).has_value()); // whatever happens in it can be saved again
  }
  CHECK(refused > 1000);
  CHECK(played > 100);
}
