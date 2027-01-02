#include <doctest/doctest.h>

#include "generate.hpp"
#include "needs.hpp"
#include "sim.hpp"
#include "trees.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <optional>
#include <string_view>
#include <vector>

using core::Need;
using core::Point;
using core::Sim;
using core::Tile;
using Doing = core::Person::Doing;
using Kind = core::Order::Kind;

namespace {

constexpr auto tiredness = Need::tiredness;
constexpr const auto& sleep = core::kind(tiredness);

std::uint32_t tired(const Sim& sim, std::uint32_t number = 1) {
  return sim.person(number)->levels.of(tiredness, sim.now());
}

bool asleep(const Sim& sim, std::uint32_t number = 1) { return sim.person(number)->doing == Doing::sleeping; }

/** The way they're sleeping, or nothing while they aren't */
std::string_view how(const Sim& sim, std::uint32_t number = 1) {
  return asleep(sim, number) ? sleep.ways[sim.person(number)->jobs.front().way].name : "";
}

/** Until something is so, or far too long has gone by */
template <typename Is> void until(Sim& sim, const Is& is) {
  for (int i = 0; i < 30000 && !is(); ++i) sim.tick();
  REQUIRE(is());
}

/** Until they're about to be tired enough to go to sleep */
void tire(Sim& sim, std::uint32_t number = 1) {
  until(sim, [&] { return tired(sim, number) >= sleep.presses - 1; });
}

/** The same, going back and forth, as with nothing to do they'd go to a bed or a home sooner */
void tirePacing(Sim& sim) {
  const auto at = sim.person(1)->at;
  until(sim, [&] {
    if (sim.person(1)->jobs.size() < 3) {
      for (const auto x : {at.x + 1, at.x}) sim.order({sim.now() + 1, 1, Kind::walk, {x, at.y}});
    }
    return tired(sim) >= sleep.presses - 1;
  });
}

/** Sleeps, and then wakes */
void nap(Sim& sim) {
  until(sim, [&] { return asleep(sim); });
  until(sim, [&] { return !asleep(sim) && sim.person(1)->jobs.empty(); });
}

/** A level floor of stone from the chest to the right, with nothing over it. Returns the row to stand in. */
std::int32_t flatten(Sim& sim, std::int32_t wide = 60) {
  const auto [left, row] = sim.chestAt();
  for (auto x = left - 5; x <= left + wide; ++x) {
    for (auto y = row - 40; y <= row; ++y) sim.land().set(x, y, Tile::air, 99);
    for (auto y = row + 1; y <= row + 3; ++y) sim.land().set(x, y, Tile::stone, 99);
  }
  return row;
}

/** The same, with every tree gone that anyone could see from near the chest, and what fell from them */
std::int32_t treeless(Sim& sim) {
  for (auto x = sim.chestAt().x - 300; x <= sim.chestAt().x + 300; ++x) {
    const auto ground = core::surface(sim.land().from(), x);
    sim.land().pickUp(x, ground - 1, Tile::fruit, core::mostUnder);
    for (auto y = ground - 20; y < ground; ++y) sim.land().set(x, y, Tile::air, 99);
  }
  const auto row = flatten(sim);
  // With no hollow under it, or the ground would be thought to be down there
  for (auto x = sim.chestAt().x - 5; x <= sim.chestAt().x + 60; ++x) {
    for (auto y = row + 4; y < core::surface(sim.land().from(), x); ++y)
      sim.land().set(x, y, Tile::stone, 99);
  }
  return row;
}

void addBed(Sim& sim, Point at) { sim.land().put({.what = Tile::bed, .x = at.x, .y = at.y, .by = 99}); }

void join(Sim& sim, Point at) { CHECK(sim.order({sim.now() + 1, 0, Kind::join, at})); }

}

TEST_CASE("a need goes up by itself, up to a point, and work slows down with it") {
  core::Levels levels;
  levels.set(tiredness, 100, 50);
  CHECK(levels.of(tiredness, 50) == 100);
  CHECK(levels.of(tiredness, 80) == 130);
  CHECK(levels.of(tiredness, 1'000'000) == sleep.most);
  CHECK(levels.of(tiredness, std::numeric_limits<std::uint64_t>::max()) == sleep.most);
  const auto slower = [](std::uint32_t tired, std::uint32_t hungry) {
    core::Levels some;
    some.set(Need::tiredness, tired, 0);
    some.set(Need::hunger, hungry, 0);
    return some.slower(0);
  };
  const auto& food = core::kind(Need::hunger);
  CHECK(slower(sleep.slowsFrom, food.slowsFrom) == 0);
  CHECK(slower(sleep.presses, 0) == 50);
  CHECK(slower(0, food.presses) == 50);
  CHECK(slower(sleep.most, food.most) == sleep.slowest + food.slowest); // they add up
}

TEST_CASE("each way to meet a need is better than the next, or as good if it's the same thing") {
  for (const auto& need : core::needs) {
    CAPTURE(need.name);
    for (std::size_t i = 1; i < need.ways.size(); ++i) {
      const auto &better = need.ways[i - 1], &worse = need.ways[i];
      const bool same = better.thing == worse.thing && better.where != worse.where;
      CHECK((same || better.eases > worse.eases));
      CHECK((same || better.downTo < worse.downTo));
      CHECK(better.eases >= worse.eases);
      CHECK(better.downTo <= worse.downTo);
    }
  }
}

TEST_CASE("nobody comes already tired enough to sleep, and those who come together aren't alike") {
  Sim sim(1);
  for (int i = 0; i < 19; ++i) join(sim, sim.chestAt());
  sim.tick();
  std::vector<std::uint32_t> found;
  for (std::uint32_t number = 1; number <= 20; ++number) found.push_back(tired(sim, number));
  CHECK(std::ranges::max(found) <= sleep.presses / 2);
  std::ranges::sort(found);
  CHECK(std::ranges::adjacent_find(found) == found.end());
}

TEST_CASE("with a bed near they sleep in it, and wake nearly rested, as it isn't in a house") {
  Sim sim(1);
  const auto row = flatten(sim);
  const Point bed{sim.chestAt().x + 12, row};
  tire(sim); // before there's a bed, or they'd go to it sooner, with nothing else to do
  CHECK(sim.person(1)->jobs.empty());
  addBed(sim, bed);
  until(sim, [&] { return asleep(sim); });
  CHECK(how(sim) == "bed");
  CHECK(sim.person(1)->at == bed);
  until(sim, [&] { return !asleep(sim) && sim.person(1)->jobs.empty(); });
  CHECK(tired(sim) >= sleep.ways[1].downTo);
  CHECK(tired(sim) <= sleep.ways[1].downTo + 1);
}

TEST_CASE("without one they sleep where they are, never get quite rested, and are tired again sooner") {
  Sim sim(1), better(1);
  const Point bed{better.chestAt().x + 3, flatten(better)};
  flatten(sim);
  tire(sim);
  tire(better);
  addBed(better, bed);
  const auto at = sim.person(1)->at;
  nap(sim);
  CHECK(sim.person(1)->at == at);
  CHECK(tired(sim) >= sleep.ways.back().downTo);
  CHECK(tired(sim) <= sleep.ways.back().downTo + 1);
  nap(better);
  better.land().take(bed.x, bed.y);
  tire(sim);
  tire(better);
  CHECK(sim.now() + 4000 < better.now());
}

TEST_CASE("they put off what they're doing to sleep, and then finish it") {
  Sim sim(1);
  const auto row = flatten(sim);
  tire(sim);
  addBed(sim, {sim.chestAt().x + 6, row});
  const auto left = sim.chestAt().x + 20;
  for (auto x = left; x < left + 30; ++x) sim.order({sim.now() + 1, 1, Kind::dig, {x, row + 1}});
  until(sim, [&] { return asleep(sim); });
  CHECK(sim.person(1)->at.x == sim.chestAt().x + 6);
  CHECK(sim.person(1)->jobs.size() > 20);
  until(sim, [&] { return sim.person(1)->jobs.empty(); });
  for (auto x = left; x < left + 30; ++x) CHECK(sim.land().front(x, row + 1) == Tile::air);
}

TEST_CASE("work takes someone tired or hungry longer, and walking doesn't") {
  const auto takes = [](bool late) {
    Sim sim(1);
    flatten(sim);
    if (late) {
      until(sim, [&] {
        return tired(sim) >= sleep.slowsFrom + 1000 && sim.person(1)->levels.slower(sim.now()) >= 40 &&
               sim.person(1)->jobs.empty();
      });
    }
    const auto slower = sim.person(1)->levels.slower(sim.now() + 1);
    CHECK((slower > 0) == late);
    const Point at{sim.person(1)->at.x + 1, sim.person(1)->at.y + 1};
    sim.land().set(at.x, at.y, Tile::stone, 99);
    sim.order({sim.now() + 1, 1, Kind::dig, at});
    sim.tick();
    REQUIRE(sim.person(1)->doing == Doing::digging);
    return (sim.person(1)->end - sim.person(1)->start) * 100 / (100 + slower);
  };
  const auto fresh = takes(false), late = takes(true);
  CHECK(late >= fresh - 1);
  CHECK(late <= fresh + 1);

  Sim sim(1);
  const auto row = flatten(sim);
  until(sim, [&] { return tired(sim) >= sleep.presses - 300; });
  sim.order({sim.now() + 1, 1, Kind::walk, {sim.chestAt().x + 10, row}});
  sim.tick();
  CHECK(sim.person(1)->end - sim.person(1)->start == core::walking);
}

TEST_CASE("a bed holds one, and whoever finds it taken sleeps somewhere else") {
  Sim sim(1);
  const auto row = flatten(sim);
  const auto x = sim.chestAt().x;
  addBed(sim, {x + 6, row});
  addBed(sim, {x + 10, row});
  for (int i = 0; i < 11; ++i) join(sim, {x + 1 + i, row});
  std::size_t most = 0;
  bool ground = false;
  for (int i = 0; i < 60000; ++i) {
    sim.tick();
    std::vector<std::int32_t> beds;
    for (std::uint32_t number = 1; number <= 12; ++number) {
      if (how(sim, number) == "bed") beds.push_back(sim.person(number)->at.x);
      ground |= how(sim, number) == "ground";
    }
    most = std::max(most, beds.size());
    std::ranges::sort(beds);
    REQUIRE(std::ranges::adjacent_find(beds) == beds.end());
  }
  CHECK(most == 2);
  CHECK(ground); // as they would sooner than wait
}

TEST_CASE("a bed that someone was on the way to is free again when they're told to stop") {
  Sim sim(1);
  const auto row = flatten(sim);
  const Point bed{sim.chestAt().x + 30, row};
  tire(sim);
  addBed(sim, bed);
  until(sim, [&] { return !sim.person(1)->jobs.empty(); });
  // Shut in, by walls too high to climb
  for (const auto x : {sim.person(1)->at.x - 2, sim.person(1)->at.x + 2}) {
    for (auto y = row - 80; y <= row + 3; ++y) sim.land().set(x, y, Tile::bedrock, 99);
  }
  for (auto x = sim.person(1)->at.x - 1; x <= sim.person(1)->at.x + 1; ++x)
    sim.land().set(x, row + 1, Tile::bedrock, 99);
  sim.order({sim.now() + 1, 1, Kind::stop, {}});
  until(sim, [&] { return asleep(sim); });
  CHECK(how(sim) == "ground");
  join(sim, {bed.x + 5, row});
  sim.tick();
  until(sim, [&] { return asleep(sim, 2); });
  CHECK(sim.person(2)->at == bed);
}

TEST_CASE("one that's very far away isn't worth going to, and one that can't be got to is given up on") {
  Sim far(1);
  const auto row = flatten(far, 400);
  tire(far);
  addBed(far, {far.chestAt().x + 390, row});
  until(far, [&] { return asleep(far); });
  CHECK(how(far) == "ground");

  Sim shut(1);
  flatten(shut);
  const Point bed{shut.chestAt().x + 10, row};
  tire(shut);
  addBed(shut, bed);
  for (auto y = row - 2; y <= row + 1; ++y) {
    for (auto x = bed.x - 1; x <= bed.x + 2; ++x) {
      const bool inside = y >= row - 1 && y <= row && x >= bed.x && x <= bed.x + 1;
      if (!inside) shut.land().set(x, y, Tile::bedrock, 99);
    }
  }
  const auto before = shut.now();
  until(shut, [&] { return asleep(shut); });
  CHECK(how(shut) == "ground");
  CHECK(shut.now() - before < 120 * core::ticksPerSecond);
}

TEST_CASE("when the bed or the floor goes from under them they notice, and sleep on") {
  Sim sim(1);
  const auto row = flatten(sim);
  const Point bed{sim.chestAt().x + 6, row};
  tire(sim);
  addBed(sim, bed);
  until(sim, [&] { return asleep(sim); });
  for (int i = 0; i < 100; ++i) sim.tick();
  sim.land().take(bed.x, bed.y);
  for (int i = 0; i < 40; ++i) sim.tick();
  CHECK(how(sim) == "ground");
  for (auto y = row + 1; y <= row + 3; ++y) sim.land().set(bed.x, y, Tile::air, 99);
  sim.land().set(bed.x, row + 4, Tile::stone, 99);
  for (int i = 0; i < 40; ++i) sim.tick();
  CHECK(sim.person(1)->at == Point{bed.x, row + 3});
  CHECK(how(sim) == "ground");
  until(sim, [&] { return !asleep(sim) && sim.person(1)->jobs.empty(); });
  CHECK(tired(sim) <= sleep.ways.back().downTo + 1);
}

TEST_CASE("in a home the one there's no bed for sleeps on the floor, which beats the ground") {
  Sim sim(2);
  for (int i = 0; i < 3; ++i) sim.order({1, 1, Kind::give, {}, Tile::coal});
  sim.order({1, 1, Kind::unload, {}});
  for (int i = 0; i < 5; ++i) sim.order({1, 0, Kind::join, sim.chestAt()});
  const Point corner{12, core::surface(2, 12) - 2};
  for (const auto each : {1U, 2U}) sim.order({2, each, Kind::home, corner, Tile::planks, {6, 2}});
  until(sim, [&] { return !sim.finished().empty(); });
  bool bed = false, house = false;
  for (int i = 0; i < 40000; ++i) {
    sim.tick();
    for (std::uint32_t each = 1; each <= 6; ++each) {
      bed |= how(sim, each) == "house-bed";
      if (how(sim, each) != "house") continue;
      house = true;
      CHECK(sim.finished().front().covers(sim.person(each)->at));
    }
  }
  CHECK(bed);
  // Two who build together may have made a bed each
  CHECK((house || sim.land().all(Tile::bed).size() > 1));
}

TEST_CASE("a bed in a house is better than one by itself, until it's no longer a house") {
  Sim sim(2);
  sim.order({1, 1, Kind::give, {}, Tile::coal});
  sim.order({1, 1, Kind::unload, {}});
  const Point corner{12, core::surface(2, 12) - 2};
  sim.order({2, 1, Kind::home, corner, Tile::planks, {6, 2}});
  until(sim, [&] { return !sim.finished().empty() && sim.person(1)->jobs.empty(); });
  const auto beds = sim.land().all(Tile::bed);
  REQUIRE(beds.size() == 1);
  const Point housed{beds.front().x, beds.front().y};
  const Point bare{sim.chestAt().x - 4, sim.chestAt().y};
  for (auto x = bare.x; x <= bare.x + 3; ++x) {
    sim.land().set(x, bare.y, Tile::air, 99);
    sim.land().set(x, bare.y + 1, Tile::stone, 99);
  }
  sim.order({sim.now() + 1, 1, Kind::walk, bare});
  sim.tick();
  until(sim, [&] { return sim.person(1)->jobs.empty(); });
  CHECK(sim.person(1)->at == bare);
  tirePacing(sim);
  addBed(sim, bare); // right where they are
  until(sim, [&] { return asleep(sim); });
  CHECK(how(sim) == "house-bed");
  CHECK(sim.person(1)->at == housed);

  // Without its door it's a bed like any other, which they notice
  const auto door = sim.finished().front().openings.front().at;
  sim.order({sim.now() + 1, 0, Kind::join, {door.x, door.y}});
  sim.order({sim.now() + 2, 2, Kind::dig, door});
  until(sim, [&] { return sim.finished().empty(); });
  for (int i = 0; i < 25; ++i) sim.tick();
  CHECK(how(sim) == "bed");
  until(sim, [&] { return !asleep(sim) && sim.person(1)->jobs.empty(); });
  CHECK(tired(sim) >= sleep.ways[1].downTo);
}

TEST_CASE("someone who's tired uses a bed near the chest when they come to unload") {
  Sim sim(1);
  const auto row = treeless(sim);
  until(sim, [&] { return tired(sim) >= sleep.slowsFrom + 1000; });
  addBed(sim, {sim.chestAt().x + 5, row});
  sim.order({sim.now() + 1, 1, Kind::give, {}, Tile::earth});
  sim.order({sim.now() + 1, 1, Kind::unload, {}});
  for (int i = 0; i < 100; ++i) sim.tick();
  CHECK(how(sim) == "bed");
  CHECK(tired(sim) < sleep.presses);

  Sim without(1); // when they'd get no better than the ground, they wait until they have to
  treeless(without);
  until(without, [&] { return tired(without) >= sleep.slowsFrom + 1000; });
  without.order({without.now() + 1, 1, Kind::give, {}, Tile::earth});
  without.order({without.now() + 1, 1, Kind::unload, {}});
  for (int i = 0; i < 100; ++i) without.tick();
  CHECK_FALSE(asleep(without));
}

TEST_CASE("sleeping, and going to bed, carry on from a save at any tick") {
  Sim sim(1);
  const auto row = flatten(sim);
  const auto x = sim.chestAt().x;
  addBed(sim, {x + 20, row});
  for (int i = 0; i < 4; ++i) join(sim, {x + 2 * i, row});
  for (std::uint32_t number = 1; number <= 5; ++number)
    sim.order({2, number, Kind::clear, {x + 25, row + 1}, Tile::air, {20, 3}});
  int slept = 0;
  for (int i = 0; i < 24000; ++i) {
    bool resting = false;
    for (std::uint32_t number = 1; number <= 5 && sim.person(number) != nullptr; ++number) {
      const auto& jobs = sim.person(number)->jobs;
      resting |=
          std::ranges::any_of(jobs, [](const core::Job& job) { return core::needFor(job.kind).has_value(); });
    }
    if (!resting || i % 7 != 0) {
      sim.tick();
      continue;
    }
    ++slept;
    auto again = Sim::load(sim.save());
    REQUIRE(again.has_value());
    if (!again) return;
    for (int more = 0; more < 7; ++more, ++i) {
      again->tick();
      sim.tick();
    }
    REQUIRE(again->hash() == sim.hash());
  }
  CHECK(slept > 100);
}

TEST_CASE("nobody going home digs the floor from under a bed, when they can go around") {
  Sim sim(1);
  const auto row = flatten(sim);
  const auto x = sim.chestAt().x;
  for (auto at = x + 2; at < x + 18; at += 2) addBed(sim, {at, row});
  sim.order({1, 1, Kind::walk, {x + 24, row}});
  sim.order({1, 1, Kind::clear, {x + 22, row + 1}, Tile::air, {6, 40}});
  until(sim, [&] { return sim.now() > 10 && sim.person(1)->jobs.empty(); });
  sim.order({sim.now() + 1, 1, Kind::unload, {}});
  sim.tick();
  until(sim, [&] { return sim.person(1)->jobs.empty(); });
  CHECK(sim.chest().total() > 200);
  CHECK(sim.land().all(Tile::bed).size() == 8);
}

TEST_CASE("a crew with beds gets more done than one without") {
  constexpr std::int32_t crew = 8;
  const auto digs = [](std::uint64_t seed, bool beds) {
    Sim sim(seed);
    const auto row = flatten(sim, 80);
    const auto x = sim.chestAt().x;
    for (std::int32_t i = 1; i < crew; ++i) join(sim, {x + i, row});
    for (std::int32_t i = 0; beds && i < crew; ++i) addBed(sim, {x + 2 + 2 * i, row});
    // A shaft each, deeper than they'll get
    for (std::int32_t part = 0; part < 13; ++part) {
      for (std::int32_t i = 1; i <= crew; ++i) {
        const Point corner{x + 16 + 7 * i, row + 1 + 20 * part};
        sim.order({2, static_cast<std::uint32_t>(i), Kind::clear, corner, Tile::air, {6, 20}});
      }
    }
    for (int i = 0; i < 48000; ++i) sim.tick(); // 40 minutes
    auto dug = sim.chest().total();
    for (std::uint32_t number = 1; sim.person(number) != nullptr; ++number) {
      CHECK_FALSE(sim.person(number)->jobs.empty());
      dug += sim.person(number)->carried.total();
    }
    return dug;
  };
  // Over several, as what they run into while digging counts for more in any one
  std::uint64_t with = 0, without = 0;
  for (std::uint64_t seed = 1; seed <= 8; ++seed) {
    with += digs(seed, true);
    without += digs(seed, false);
  }
  MESSAGE("tiles kept in 8 times 40 minutes: with beds ", with, ", without ", without);
  CHECK(with * 100 > without * 101); // it was 103 over 48 seeds, on 30 December 2026
}

namespace {

constexpr auto hunger = Need::hunger;
constexpr const auto& food = core::kind(hunger);

std::uint32_t hungry(const Sim& sim, std::uint32_t number = 1) {
  return sim.person(number)->levels.of(hunger, sim.now());
}

bool eating(const Sim& sim, std::uint32_t number = 1) { return sim.person(number)->doing == Doing::eating; }

/** How hungry fruit leaves them */
constexpr auto afterFruit = std::ranges::find(food.ways, "fruit", &core::Way::name)->downTo;

/** What they're eating, or nothing while they aren't */
std::string_view meal(const Sim& sim, std::uint32_t number = 1) {
  return eating(sim, number) ? food.ways[sim.person(number)->jobs.front().way].name : "";
}

/** A tree with ripe fruit on it, and none on the ground yet. Returns where one that falls comes to lie. */
Point addTree(Sim& sim, Point foot) {
  for (auto y = foot.y - 3; y <= foot.y; ++y) sim.land().set(foot.x, y, Tile::trunk, 99);
  const auto top = foot.y - 3;
  for (const auto& leaf : core::crown)
    sim.land().set(foot.x + leaf.across, top + leaf.down, Tile::leaves, 99);
  const Point ripe{foot.x + core::fruiting.across, top + core::fruiting.down};
  sim.land().set(ripe.x, ripe.y, Tile::fruit, 99);
  CHECK(sim.fruitOn(foot) == ripe);
  return {ripe.x, sim.land().rowUnder(ripe.x, ripe.y)};
}

std::uint32_t bagged(const Sim& sim, std::uint32_t number = 1) {
  return sim.person(number)->carried.count(Tile::fruit);
}

std::uint32_t lying(Sim& sim, Point at) { return sim.land().lying(at.x, at.y, Tile::fruit); }

void drop(Sim& sim, Point at, std::uint32_t count = 1) {
  CHECK(sim.land().let(at.x, at.y, Tile::fruit, count) == at.y);
}

}

TEST_CASE("someone hungry eats fruit off the ground, and the tree over it drops more after a while") {
  Sim sim(1);
  const auto row = treeless(sim);
  const Point foot{sim.chestAt().x + 12, row};
  const auto under = addTree(sim, foot);
  CHECK(under == Point{foot.x + 1, row});
  drop(sim, under, core::mostUnder);
  until(sim, [&] { return eating(sim); });
  CHECK(meal(sim) == "fruit");
  CHECK(sim.person(1)->at == under);
  CHECK(lying(sim, under) == core::mostUnder); // until they've had it
  CHECK(sim.fruitOn(foot));
  until(sim, [&] { return !eating(sim); });
  CHECK(sim.person(1)->jobs.empty());
  CHECK(hungry(sim) == afterFruit);
  CHECK(lying(sim, under) == core::mostUnder - 1);
  const auto ate = sim.now();
  std::uint32_t before = 0; // as they may eat another by then
  until(sim, [&] {
    before = sim.fruitOn(foot) ? lying(sim, under) : before;
    return !sim.fruitOn(foot);
  });
  CHECK(lying(sim, under) == before + 1);
  until(sim, [&] { return sim.fruitOn(foot).has_value(); });
  CHECK(sim.now() - ate >= 5 * 60 * core::ticksPerSecond);
  CHECK(sim.now() - ate <= 7 * 60 * core::ticksPerSecond);
}

TEST_CASE("fruit that's still in the tree is out of reach") {
  Sim sim(1);
  const auto row = treeless(sim);
  const Point foot{sim.chestAt().x + 3, row};
  addTree(sim, foot);
  until(sim, [&] { return eating(sim); });
  CHECK(std::abs(sim.person(1)->at.x - foot.x) > 200); // so they've gone to look for some
  CHECK(sim.fruitOn(foot));
}

TEST_CASE("with none in sight they go and look, further from the chest each time, and eat only where there's "
          "some") {
  Sim sim(1);
  treeless(sim);
  until(sim, [&] { return hungry(sim) >= food.presses; });
  std::vector<std::int32_t> places;
  for (int i = 0; i < 6000 && !eating(sim); ++i) {
    sim.tick();
    const auto& jobs = sim.person(1)->jobs;
    REQUIRE(!jobs.empty());
    REQUIRE(jobs.front().kind == core::Job::Kind::eat);
    const auto far = std::abs(jobs.front().at.x - sim.chestAt().x);
    if (places.empty() || places.back() != far) places.push_back(far);
  }
  REQUIRE(eating(sim));
  CHECK(places.size() > 3);
  CHECK(std::ranges::is_sorted(places));
  CHECK(places.back() > 300); // as there's none any nearer
  CHECK(lying(sim, sim.person(1)->at) >= 1);
}

TEST_CASE("a hungry crowd whose woods are gone finds others, and then gets on with its work") {
  Sim sim(1);
  const auto row = treeless(sim);
  const auto x = sim.chestAt().x;
  constexpr std::uint32_t crowd = 12;
  for (std::uint32_t i = 1; i < crowd; ++i) join(sim, {x + static_cast<std::int32_t>(i), row});
  sim.tick();
  const auto roomOf = [&](std::uint32_t number) {
    return Point{x + 4 * static_cast<std::int32_t>(number), row + 1};
  };
  for (std::uint32_t number = 1; number <= crowd; ++number)
    sim.order({sim.now() + 1, number, Kind::clear, roomOf(number), Tile::air, {3, 60}});
  std::vector<std::uint32_t> meals(crowd + 1);
  for (int i = 0; i < 60000; ++i) {
    sim.tick();
    for (std::uint32_t number = 1; number <= crowd; ++number) {
      const auto what = meal(sim, number);
      if (what.empty()) continue;
      ++meals.at(number);
      const auto& way = food.ways[sim.person(number)->jobs.front().way];
      const auto at = sim.person(number)->at;
      const auto there = way.where == core::Way::Where::carried ? sim.person(number)->carried.count(way.thing)
                         : way.where == core::Way::Where::chest ? sim.chest().count(way.thing)
                                                                : sim.land().lying(at.x, at.y, way.thing);
      // Unless someone just dug the ground out from under them, and it fell
      if (!core::stands(sim.land(), sim.person(number)->at)) continue;
      REQUIRE(there >= 1);
    }
  }
  for (std::uint32_t number = 1; number <= crowd; ++number) {
    CAPTURE(number);
    CHECK(meals.at(number) > 0);
    CHECK(sim.person(number)->jobs.size() <= 5); // only eating or the like, perhaps on the way to the chest
  }
  CHECK(sim.chest().total() > crowd * 3 * 60 / 2); // of all there was to dig
}

TEST_CASE("with no way to any food they work on, as slow as hunger makes them, and go once there is a way") {
  Sim sim(1);
  const auto row = treeless(sim);
  const auto x = sim.chestAt().x;
  drop(sim, {x + 20, row}, 3);
  // Shut in, with something to dig
  const auto wall = [&](Tile what) {
    for (auto y = row - 5; y <= row + 5; ++y) {
      for (auto at = x - 6; at <= x + 6; ++at) {
        if (std::abs(at - x) == 6 || std::abs(y - row) == 5) sim.land().set(at, y, what, 99);
      }
    }
  };
  wall(Tile::bedrock);
  until(sim, [&] { return hungry(sim) >= food.presses + 1000; });
  CHECK_FALSE(eating(sim));
  CHECK(sim.person(1)->levels.slower(sim.now()) >= 50);
  sim.order({sim.now() + 1, 1, Kind::dig, {x + 3, row + 1}});
  for (int i = 0; i < 3000; ++i) sim.tick();
  CHECK(sim.land().front(x + 3, row + 1) == Tile::air);
  auto again = Sim::load(sim.save()); // when they'll next look is kept too
  REQUIRE(again.has_value());
  wall(Tile::air);
  for (auto at = x - 6; at <= x + 6; ++at) sim.land().set(at, row + 5, Tile::stone, 99);
  for (const auto at : {x - 6, x + 6}) {
    for (auto y = row + 1; y <= row + 5; ++y) sim.land().set(at, y, Tile::stone, 99);
  }
  until(sim, [&] { return eating(sim); });
  CHECK(sim.person(1)->at == Point{x + 20, row});
}

TEST_CASE("someone hungry with a full bag digs their way to food, and doesn't go by the chest first") {
  Sim sim(1);
  const auto row = treeless(sim);
  const auto x = sim.chestAt().x;
  const Point at{x + 30, row};
  drop(sim, at);
  // Shut in under a roof, by walls that they can dig through
  for (auto each = x + 12; each <= x + 18; ++each) sim.land().set(each, row - 3, Tile::stone, 99);
  for (const auto each : {x + 12, x + 18}) {
    for (auto y = row - 3; y <= row; ++y) sim.land().set(each, y, Tile::stone, 99);
  }
  join(sim, {x + 15, row});
  sim.tick();
  for (std::uint32_t i = 0; i < core::personSlots; ++i)
    sim.order({sim.now() + 1, 2, Kind::give, {}, Tile::granite});
  until(sim, [&] {
    const auto& jobs = sim.person(2)->jobs;
    REQUIRE((jobs.empty() || jobs.front().kind == core::Job::Kind::eat));
    return eating(sim, 2);
  });
  CHECK(sim.chest().total() == 0);
}

TEST_CASE("each fruit is for one of them, and as many eat at a place as there are") {
  Sim sim(1);
  const auto row = treeless(sim);
  const auto x = sim.chestAt().x;
  const std::vector<Point> places{{x + 10, row}, {x + 16, row}};
  drop(sim, places[0], 3);
  drop(sim, places[1], 1);
  for (int i = 0; i < 5; ++i) join(sim, {x + 1 + i, row});
  sim.tick();
  std::uint32_t together = 0, meals = 0;
  std::vector<std::string_view> before(7);
  for (int i = 0; i < 15000; ++i) {
    sim.tick();
    for (const auto place : places) {
      std::uint32_t here = 0;
      for (std::uint32_t number = 1; number <= 6; ++number)
        here += meal(sim, number) == "fruit" && sim.person(number)->at == place ? 1 : 0;
      REQUIRE(here <= lying(sim, place));
      together = std::max(together, here);
    }
    for (std::uint32_t number = 1; number <= 6; ++number) {
      const auto now = meal(sim, number);
      const bool here = std::ranges::contains(places, sim.person(number)->at); // and not further off, later
      meals += here && now == "fruit" && before.at(number) != "fruit" ? 1 : 0;
      before.at(number) = now;
    }
  }
  CHECK(together >= 2);
  CHECK(meals == 4);
  CHECK(lying(sim, places[0]) + lying(sim, places[1]) == 0);
}

TEST_CASE("fruit falls when the ground under it is dug away, and they go to where it is by then") {
  for (const bool late : {false, true}) {
    CAPTURE(late);
    Sim sim(1);
    const auto row = treeless(sim);
    const Point at{sim.chestAt().x + 20, row};
    drop(sim, at);
    const auto undermine = [&] { sim.land().set(at.x, row + 1, Tile::air, 99); };
    if (!late) undermine();
    until(sim, [&] { return !sim.person(1)->jobs.empty(); });
    if (late) undermine(); // once they've set off
    CHECK(lying(sim, at) == 0);
    CHECK(lying(sim, {at.x, row + 1}) == 1);
    for (int i = 0; i < 1000; ++i) sim.tick();
    CHECK(sim.person(1)->jobs.empty());
    CHECK(lying(sim, {at.x, row + 1}) == 0);
    CHECK(hungry(sim) < food.presses);
  }
}

TEST_CASE("a meal that's cut short feeds nobody, and leaves the fruit") {
  Sim sim(1);
  const auto row = treeless(sim);
  const Point at{sim.chestAt().x + 8, row};
  drop(sim, at);
  until(sim, [&] { return eating(sim); });
  for (int i = 0; i < 50; ++i) sim.tick();
  sim.order({sim.now() + 1, 1, Kind::stop, {}});
  sim.tick();
  CHECK(hungry(sim) > food.presses);
  CHECK(lying(sim, at) == 1);
  until(sim, [&] { return eating(sim); }); // from the start
  // And when it goes they look for more
  sim.land().pickUp(at.x, at.y, Tile::fruit, 1);
  const Point other{at.x + 30, row};
  drop(sim, other);
  until(sim, [&] { return !eating(sim); });
  CHECK(hungry(sim) > food.presses);
  until(sim, [&] { return eating(sim); });
  CHECK(sim.person(1)->at == other);
}

TEST_CASE("whoever cuts a tree plants one of its fruit, but eats first if they're hungry") {
  bool eatenAll = false, plantedAfter = false;
  for (std::uint64_t seed = 1; seed <= 12; ++seed) {
    for (const bool starved : {false, true}) {
      CAPTURE(seed);
      CAPTURE(starved);
      Sim sim(seed);
      const auto row = treeless(sim);
      const Point foot{sim.chestAt().x + 3, row};
      addTree(sim, foot);
      const auto ripe = sim.fruitOn(foot).value_or(foot);
      sim.land().set(ripe.x, ripe.y, Tile::leaves, 99); // so that only one or two fall
      sim.land().set(foot.x, row + 1, Tile::earth, 99);
      if (starved) until(sim, [&] { return hungry(sim) >= food.presses - 20; });
      sim.order({sim.now() + 1, 1, Kind::dig, foot});
      until(sim, [&] { return sim.land().front(foot.x, row) != Tile::trunk; });
      const auto left = [&] { return lying(sim, {foot.x - 1, row}) + lying(sim, {foot.x + 1, row}); };
      const auto fell = left();
      REQUIRE(fell >= 1);
      REQUIRE(fell <= 2);
      const auto planted = [&] { return sim.land().front(foot.x, row) == Tile::sapling; };
      bool ate = false;
      for (int i = 0; i < 400; ++i) {
        sim.tick();
        if (!starved) CHECK_FALSE(eating(sim));
        if (!ate && eating(sim)) CHECK_FALSE(planted());
        ate |= meal(sim) == "fruit";
      }
      CHECK(ate == starved);
      CHECK(planted() == (!starved || fell == 2));
      CHECK(left() == (starved ? 0 : fell - 1));
      CHECK_FALSE(sim.person(1)->carried.has(Tile::fruit));
      eatenAll |= starved && fell == 1;
      plantedAfter |= starved && fell == 2;
    }
  }
  CHECK(eatenAll);
  CHECK(plantedAfter);
}

TEST_CASE("with two needs pressing they see to both, one after the other, and then get on with their work") {
  Sim sim(1);
  const auto row = treeless(sim);
  const auto x = sim.chestAt().x;
  drop(sim, {x + 10, row}, 50);
  // Hunger comes to press while they sleep, as nobody gets up for that
  int together = 0;
  bool ate = false;
  for (int i = 0; i < 100000 && together == 0; ++i) {
    const bool slept = asleep(sim);
    if (slept && hungry(sim) >= food.presses) {
      sim.order({sim.now() + 1, 1, Kind::dig, {x + 20, row + 1}});
      until(sim, [&] { return !asleep(sim); });
      ++together;
    }
    sim.tick();
  }
  REQUIRE(together == 1);
  for (int i = 0; i < 3000 && !sim.person(1)->jobs.empty(); ++i) {
    ate |= eating(sim);
    if (!ate) CHECK(sim.land().front(x + 20, row + 1) == Tile::stone);
    sim.tick();
  }
  CHECK(ate);
  CHECK(sim.person(1)->jobs.empty());
  CHECK(tired(sim) < sleep.presses);
  CHECK(hungry(sim) < food.presses);
  CHECK(sim.land().front(x + 20, row + 1) == Tile::air);
}

TEST_CASE("someone at the chest who's tired, with no bed there, still eats the fruit they pass") {
  Sim sim(1);
  const auto row = treeless(sim);
  const auto enough = afterFruit + 1000; // for it to be worth going for
  until(sim, [&] { return tired(sim) >= sleep.slowsFrom + 500 && hungry(sim) >= enough; });
  REQUIRE(sim.person(1)->jobs.empty());
  REQUIRE(hungry(sim) < food.presses);
  drop(sim, {sim.chestAt().x + 5, row});
  sim.order({sim.now() + 1, 1, Kind::give, {}, Tile::earth});
  sim.order({sim.now() + 1, 1, Kind::unload, {}});
  for (int i = 0; i < 60; ++i) sim.tick();
  CHECK(meal(sim) == "fruit");
}

TEST_CASE("a tree that has just grown has no fruit yet, and one that's cut drops what's ripe and more") {
  Sim sim(1);
  const auto row = treeless(sim);
  const Point foot{sim.chestAt().x + 10, row};
  sim.land().set(foot.x, row + 1, Tile::earth, 99);
  sim.order({1, 1, Kind::give, {}, Tile::fruit});
  sim.order({1, 1, Kind::place, foot, Tile::fruit});
  until(sim, [&] { return sim.land().front(foot.x, foot.y) == Tile::trunk; });
  CHECK_FALSE(sim.fruitOn(foot));
  until(sim, [&] { return sim.fruitOn(foot).has_value(); });
  const auto fruit = sim.fruitOn(foot).value_or(foot);
  CHECK(sim.land().front(fruit.x, fruit.y) == Tile::fruit);
  const auto left = [&] { return lying(sim, {foot.x - 1, row}) + lying(sim, {foot.x + 1, row}); };
  const auto before = left();
  sim.order({sim.now() + 1, 1, Kind::dig, foot});
  sim.tick();
  until(sim, [&] { return sim.land().front(foot.x, foot.y) != Tile::trunk; });
  CHECK(sim.land().front(fruit.x, fruit.y) == Tile::air);
  CHECK(left() >= before + 2);
}

TEST_CASE("eating, and fruit that's still to come, carry on from a save at any tick") {
  Sim sim(1);
  const auto row = treeless(sim);
  const auto x = sim.chestAt().x;
  for (int i = 0; i < 3; ++i) drop(sim, addTree(sim, {x + 8 + 6 * i, row}));
  for (int i = 0; i < 3; ++i) join(sim, {x + 2 * i, row});
  int saved = 0;
  for (int i = 0; i < 24000; ++i) {
    sim.tick();
    bool busy = false;
    for (std::uint32_t number = 1; sim.person(number) != nullptr; ++number) busy |= eating(sim, number);
    if (i % (busy ? 41 : 997) != 0) continue;
    ++saved;
    auto again = Sim::load(sim.save());
    REQUIRE(again.has_value());
    if (!again) return;
    for (int more = 0; more < 30; ++more, ++i) {
      again->tick();
      sim.tick();
    }
    REQUIRE(again->hash() == sim.hash());
  }
  CHECK(saved > 40);
}

namespace {

/** How many they like to take along */
constexpr std::uint32_t packs = std::ranges::max(food.ways, {}, &core::Way::packs).packs;

/** Puts fruit in the chest */
void store(Sim& sim, std::uint32_t slots = 1) {
  for (std::uint32_t i = 0; i < slots; ++i) sim.order({sim.now() + 1, 1, Kind::give, {}, Tile::fruit});
  sim.order({sim.now() + 1, 1, Kind::unload, {}});
  sim.tick();
  until(sim, [&] { return sim.person(1)->jobs.empty(); });
  CHECK(sim.chest().count(Tile::fruit) == slots * core::mostInSlot);
  CHECK(bagged(sim) == 0);
}

/** Has them come to the chest with something, and then go to work somewhere */
void sendOff(Sim& sim, Point to) {
  sim.order({sim.now() + 1, 1, Kind::give, {}, Tile::earth});
  sim.order({sim.now() + 1, 1, Kind::unload, {}});
  sim.order({sim.now() + 1, 1, Kind::dig, to});
}

}

TEST_CASE("a miner 100 tiles down eats fruit they brought") {
  Sim sim(1);
  const auto row = treeless(sim);
  const auto x = sim.chestAt().x;
  for (int i = 0; i < 12; ++i) drop(sim, {x - 4 + 2 * (i % 2), row}, 5);
  sendOff(sim, {x + 4, row + 1});
  for (const auto down : {0, 60, 120})
    CHECK(sim.order({sim.now() + 1, 1, Kind::clear, {x + 4, row + 1 + down}, Tile::air, {2, 60}}));
  bool deep = false;
  for (int i = 0; i < 120000 && !deep; ++i) {
    sim.tick();
    deep = meal(sim) == "bag-fruit" && sim.person(1)->at.y >= row + 100;
  }
  CHECK(deep);
  const auto had = bagged(sim);
  until(sim, [&] { return !eating(sim); });
  CHECK(bagged(sim) == had - 1);
  CHECK(hungry(sim) == afterFruit);
}

TEST_CASE("fruit in the chest is eaten there, by as many as there are fruit") {
  Sim sim(1);
  const auto row = treeless(sim);
  store(sim);
  sim.order({sim.now() + 1, 1, Kind::fetch, {}, Tile::fruit});
  sim.order({sim.now() + 1, 1, Kind::place, {sim.chestAt().x + 1, row}, Tile::fruit}); // can't, on stone
  for (int i = 0; i < 5; ++i) join(sim, {sim.chestAt().x + 3 + i, row});
  sim.tick();
  until(sim, [&] { return sim.person(1)->jobs.empty(); });
  REQUIRE(sim.chest().count(Tile::fruit) == 0);
  REQUIRE(bagged(sim) == core::mostInSlot);
  // Three of them, for the six who are here
  sim.order({sim.now() + 1, 1, Kind::unload, {}});
  sim.tick();
  until(sim, [&] { return sim.person(1)->jobs.empty(); });
  std::uint32_t most = 0;
  bool looks = false;
  for (int i = 0; i < 40000; ++i) {
    std::uint32_t here = 0;
    for (std::uint32_t number = 1; number <= 6; ++number) {
      if (meal(sim, number) == "chest-fruit") {
        ++here;
        CHECK(sim.person(number)->at == sim.chestAt());
      }
      const auto& jobs = sim.person(number)->jobs;
      const bool elsewhere = !jobs.empty() && jobs.front().kind == core::Job::Kind::eat &&
                             food.ways[jobs.front().way].name == "fruit";
      if (!elsewhere) continue;
      if (!looks) CHECK(sim.chest().count(Tile::fruit) <= 6); // each left is another's
      looks = true;
    }
    REQUIRE(here <= sim.chest().count(Tile::fruit));
    most = std::max(most, here);
    sim.tick();
  }
  CHECK(most >= 1);
  CHECK(looks);
  CHECK(sim.chest().count(Tile::fruit) == 0);
}

TEST_CASE("they take food along from the chest when they've work to go to, and leave the rest") {
  Sim sim(1);
  const auto row = treeless(sim);
  store(sim, 2);
  sim.order({sim.now() + 1, 1, Kind::give, {}, Tile::earth});
  sim.order({sim.now() + 1, 1, Kind::unload, {}});
  sim.tick();
  until(sim, [&] { return sim.person(1)->jobs.empty(); });
  CHECK(bagged(sim) == 0); // as they've nowhere to be
  sendOff(sim, {sim.chestAt().x + 40, row + 1});
  sim.tick();
  until(sim, [&] { return sim.person(1)->jobs.empty(); });
  CHECK(bagged(sim) == packs);
  CHECK(sim.chest().count(Tile::fruit) == 2 * core::mostInSlot - packs);
}

TEST_CASE("someone who eats at the chest with a bag full of stone leaves it there and takes food along") {
  Sim sim(1);
  const auto row = treeless(sim);
  store(sim, 2);
  for (std::uint32_t i = 0; i < core::personSlots; ++i)
    sim.order({sim.now() + 1, 1, Kind::give, {}, Tile::stone});
  sim.tick();
  REQUIRE(sim.person(1)->carried.emptySlots() == 0);
  until(sim, [&] { return hungry(sim) >= food.presses - 1; });
  sim.order({sim.now() + 1, 1, Kind::walk, {sim.chestAt().x + 40, row}});
  until(sim, [&] { return hungry(sim) < food.presses - 1; });
  until(sim, [&] { return sim.person(1)->at.x > sim.chestAt().x + 20; });
  CHECK(bagged(sim) == packs);
  CHECK(sim.person(1)->carried.count(Tile::stone) < core::personSlots * core::mostInSlot);
}

TEST_CASE("food comes before torches and the like, when there's no slot to spare for all of it") {
  for (const bool any : {true, false}) {
    CAPTURE(any);
    Sim sim(1);
    const auto row = treeless(sim);
    if (any) store(sim);
    const auto give = [&](Tile what) { sim.order({sim.now() + 1, 1, Kind::give, {}, what}); };
    for (const auto what : {Tile::trunk, Tile::bench, Tile::copper}) give(what);
    sim.order({sim.now() + 1, 1, Kind::clear, {sim.chestAt().x + 6, row + 1}, Tile::air, {10, 3}});
    until(sim, [&] {
      return sim.person(1)->carried.tool() != core::Tool::hands && sim.person(1)->carried.has(Tile::bench);
    });
    for (const auto what : {Tile::torch, Tile::earth, Tile::copper, Tile::ladder}) give(what);
    sim.tick();
    REQUIRE(sim.person(1)->carried.emptySlots() == 0);
    const auto before = sim.chest().count(Tile::copper);
    until(sim, [&] { return sim.chest().count(Tile::copper) > before; });
    CHECK(sim.person(1)->carried.has(Tile::bench));
    CHECK((bagged(sim) > 0) == any);
    CHECK(sim.person(1)->carried.has(Tile::torch) == !any);
  }
}

TEST_CASE("they pick up what lies near the chest to take along, from one place to the next") {
  Sim sim(1);
  const auto row = treeless(sim);
  const auto x = sim.chestAt().x;
  drop(sim, {x + 4, row}, packs - 1);
  drop(sim, {x + 9, row}, 3);
  drop(sim, {x + 55, row}, 3); // too far away to go for
  const Point work{x + 20, row + 1};
  sendOff(sim, work);
  sim.tick();
  until(sim, [&] { return sim.person(1)->jobs.empty(); });
  CHECK(bagged(sim) == packs);
  CHECK(lying(sim, {x + 4, row}) == 0);
  CHECK(lying(sim, {x + 9, row}) == 2);
  CHECK(lying(sim, {x + 55, row}) == 3);
  CHECK(sim.land().front(work.x, work.y) == Tile::air);
}

TEST_CASE("grain is eaten before fruit, and lasts twice as long") {
  Sim sim(1);
  for (const auto what : {Tile::fruit, Tile::grain}) sim.order({1, 1, Kind::give, {}, what});
  std::vector<std::uint64_t> meals;
  std::string_view last;
  for (int i = 0; i < 30000 && meals.size() < 3; ++i) {
    sim.tick();
    const auto now = meal(sim);
    if (!now.empty() && last.empty()) {
      CHECK(now == "bag-grain");
      meals.push_back(sim.now());
    }
    last = now;
  }
  REQUIRE(meals.size() == 3);
  CHECK(meals[2] - meals[1] >= 6000);
  CHECK(meals[2] - meals[1] <= 6300);
  CHECK(sim.person(1)->carried.count(Tile::fruit) == core::mostInSlot);
  CHECK(sim.food().carried >= 17);
}

TEST_CASE("nobody takes along the fruit that someone else is on their way to eat") {
  Sim sim(1);
  const auto row = treeless(sim);
  const auto x = sim.chestAt().x;
  join(sim, {x + 26, row});
  sim.tick();
  const Point at{x + 14, row};
  drop(sim, at, 2);
  until(sim, [&] {
    const auto& jobs = sim.person(2)->jobs;
    return !jobs.empty() && jobs.front().kind == core::Job::Kind::eat;
  });
  REQUIRE(sim.person(2)->jobs.front().at == at);
  if (hungry(sim) < food.presses) sendOff(sim, {x - 4, row + 1});
  until(sim, [&] { return eating(sim, 2); });
  CHECK(meal(sim, 2) == "fruit");
  until(sim, [&] { return !eating(sim, 2); });
  CHECK(hungry(sim, 2) == afterFruit);
}

TEST_CASE("whoever cuts a tree with work still to do plants one, and keeps enough to eat") {
  Sim sim(1);
  const auto row = treeless(sim);
  const auto x = sim.chestAt().x;
  const Point foot{x + 5, row};
  addTree(sim, foot);
  sim.land().set(foot.x, row + 1, Tile::earth, 99);
  drop(sim, {foot.x + 6, row}, packs + 1);
  sim.order({sim.now() + 1, 1, Kind::dig, foot});
  sim.order({sim.now() + 1, 1, Kind::dig, {x + 30, row + 1}});
  sim.tick();
  until(sim, [&] { return sim.person(1)->jobs.empty(); });
  CHECK(sim.land().front(foot.x, foot.y) == Tile::sapling);
  CHECK(bagged(sim) == packs);
  CHECK(sim.land().front(x + 30, row + 1) == Tile::air);
}

TEST_CASE("taking food along, and eating it or what's in the chest, carry on from a save at any tick") {
  Sim sim(1);
  const auto row = treeless(sim);
  const auto x = sim.chestAt().x;
  store(sim);
  drop(sim, {x + 6, row}, 3);
  drop(sim, {x - 4, row}, 3);
  for (int i = 0; i < 3; ++i) join(sim, {x + 2 * i, row});
  sim.tick();
  for (std::uint32_t number = 1; number <= 3; ++number) { // and the fourth has nothing to do
    sim.order({sim.now() + 1, number, Kind::give, {}, Tile::earth});
    sim.order({sim.now() + 1, number, Kind::unload, {}});
    const Point corner{x + 8 + 8 * static_cast<std::int32_t>(number), row + 1};
    sim.order({sim.now() + 1, number, Kind::clear, corner, Tile::air, {4, 40}});
  }
  bool bag = false, chest = false, picks = false;
  const auto look = [&] {
    bool busy = false;
    for (std::uint32_t number = 1; number <= 4; ++number) {
      const auto& jobs = sim.person(number)->jobs;
      const bool picking = !jobs.empty() && jobs.front().kind == core::Job::Kind::pick;
      bag |= meal(sim, number) == "bag-fruit";
      chest |= meal(sim, number) == "chest-fruit";
      picks |= picking;
      busy |= picking || eating(sim, number);
    }
    return busy;
  };
  for (int i = 0; i < 20000; ++i) {
    if (sim.now() % 5000 < 31 && !sim.chest().count(Tile::fruit)) { // something for whoever stays there
      sim.order({sim.now() + 1, 4, Kind::give, {}, Tile::fruit});
      sim.order({sim.now() + 1, 4, Kind::unload, {}});
    }
    sim.tick();
    const bool busy = look();
    if (i % (busy ? 41 : 997) != 0) continue;
    auto again = Sim::load(sim.save());
    REQUIRE(again.has_value());
    if (!again) return;
    for (int more = 0; more < 30; ++more, ++i) {
      again->tick();
      sim.tick();
      look();
    }
    REQUIRE(again->hash() == sim.hash());
  }
  CHECK(bag);
  CHECK(chest);
  CHECK(picks);
}

namespace {

bool alive(const Sim& sim, std::uint32_t number = 1) { return sim.person(number)->alive(); }

/** A room in solid stone, so many rows under the chest, with nothing to eat in it. Returns where to stand. */
Point hollow(Sim& sim, std::int32_t down) {
  const Point at{sim.chestAt().x, sim.chestAt().y + down};
  for (auto y = at.y - 6; y <= at.y + 6; ++y) {
    for (auto x = at.x - 20; x <= at.x + 20; ++x)
      sim.land().set(x, y, y == at.y && std::abs(x - at.x) < 3 ? Tile::air : Tile::stone, 99);
  }
  return at;
}

/** The same, but in bedrock, so that there's no way out */
Point shut(Sim& sim, std::int32_t down) {
  const auto at = hollow(sim, down);
  for (auto y = at.y - 6; y <= at.y + 6; ++y) {
    for (auto x = at.x - 20; x <= at.x + 20; ++x) {
      if (std::abs(x - at.x) > 5 || std::abs(y - at.y) > 3) sim.land().set(x, y, Tile::bedrock, 99);
    }
  }
  return at;
}

}

TEST_CASE("someone who can get to no food dies, and leaves what they carried for whoever comes by") {
  Sim sim(1);
  const auto at = shut(sim, 40);
  join(sim, at);
  join(sim, {sim.chestAt().x + 1, sim.chestAt().y});
  sim.tick();
  for (const auto what : {Tile::iron, Tile::iron, Tile::planks})
    sim.order({sim.now() + 1, 2, Kind::give, {}, what});
  std::uint32_t before = 0;
  until(sim, [&] {
    before = alive(sim, 2) ? hungry(sim, 2) : before;
    return !alive(sim, 2);
  });
  CHECK(before >= food.kills - 1);
  const auto died = sim.now();
  const auto& dead = *sim.person(2);
  CHECK(dead.start == died);
  CHECK(dead.jobs.empty());
  CHECK(dead.carried.total() == 0);
  CHECK(std::ranges::count(sim.in(core::World::placeOf(dead.at.x, dead.at.y)).people, 2U) == 0);
  // They may have dug or placed some
  const auto iron = sim.land().lying(dead.at.x, dead.at.y, Tile::iron);
  CHECK(iron > 0);
  CHECK(alive(sim, 1)); // as there are trees around the chest
  CHECK(alive(sim, 3));
  CHECK(sim.food().dead == 1);
  CHECK(sim.food().people == 2);

  // Nobody can tell them anything any more, and it's all kept in a save
  CHECK(sim.preview({sim.now() + 1, 2, Kind::walk, sim.chestAt()}).why == core::Refusal::person);
  sim.order({sim.now() + 1, 2, Kind::walk, sim.chestAt()});
  auto again = Sim::load(sim.save());
  REQUIRE(again.has_value());
  if (!again) return;
  for (int i = 0; i < 500; ++i) {
    sim.tick();
    again->tick();
  }
  CHECK(again->hash() == sim.hash());
  CHECK(again->person(2)->start == died);
  CHECK(sim.person(2)->jobs.empty());

  // Someone else who walks over it has it
  const auto [x, y] = dead.at;
  const auto from = sim.land().front(x - 1, y) == Tile::air ? x - 1 : x + 1;
  sim.land().set(from, y, Tile::air, 99);
  sim.land().set(from, y + 1, Tile::stone, 99);
  join(sim, {from, y});
  sim.tick();
  sim.order({sim.now() + 1, 4, Kind::walk, {x, y}});
  for (int i = 0; i < 100; ++i) sim.tick();
  CHECK(sim.person(4)->at == Point{x, y});
  CHECK(sim.person(4)->carried.count(Tile::iron) == iron);
  CHECK(sim.land().lying(x, y, Tile::iron) == 0);
}

TEST_CASE("whoever comes to what someone left takes only what they've room for") {
  Sim sim(1);
  const auto row = flatten(sim);
  const Point at{sim.chestAt().x + 8, row};
  sim.land().let(at.x, at.y, Tile::iron, 25);
  for (std::uint32_t i = 0; i + 1 < core::personSlots; ++i) sim.order({1, 1, Kind::give, {}, Tile::granite});
  sim.order({1, 1, Kind::walk, at});
  sim.tick();
  until(sim, [&] { return sim.person(1)->jobs.empty(); });
  CHECK(sim.person(1)->carried.count(Tile::iron) == core::mostInSlot);
  CHECK(sim.land().lying(at.x, at.y, Tile::iron) == 25 - core::mostInSlot);
}

TEST_CASE("someone far down with no food left sets off sooner than someone near the surface") {
  // How hungry they are when they set off after a meal, with nothing more to eat
  const auto leaves = [](std::int32_t down, bool brings) {
    Sim sim(1);
    const auto at = hollow(sim, down);
    join(sim, at);
    if (brings) sim.order({1, 2, Kind::give, {}, Tile::fruit});
    sim.tick();
    until(sim, [&] {
      const auto& jobs = sim.person(2)->jobs;
      return !jobs.empty() && jobs.front().kind == core::Job::Kind::eat && (bagged(sim, 2) == 0) == !brings;
    });
    return hungry(sim, 2);
  };
  const auto near = leaves(10, false), far = leaves(75, false);
  CHECK(near == food.presses);
  CHECK(far < food.presses);
  CHECK(leaves(75, true) == food.presses); // when they eat what they have, where they are
}

TEST_CASE("how long the food will do counts what's shared, and what's in a bag only for whoever has it") {
  Sim sim(1);
  const auto row = treeless(sim);
  const auto least = [&] { // until someone dies who gets nothing
    std::uint32_t most = 0;
    for (std::uint32_t number = 1; sim.person(number) != nullptr; ++number)
      most = std::max(most, hungry(sim, number));
    return food.kills - most;
  };
  join(sim, {sim.chestAt().x + 2, row});
  sim.tick();
  auto found = sim.food();
  CHECK(found.people == 2);
  CHECK(found.stored + found.carried + found.lying == 0);
  CHECK(found.lasts == least());
  drop(sim, {sim.chestAt().x + 4, row}, 2);
  const auto more = sim.food();
  CHECK(more.lying == 2);
  const auto before = found.lasts.value_or(0), after = more.lasts.value_or(0);
  CHECK(after > before);
  // Far more than they need, but one of them has it all
  for (int i = 0; i < 5; ++i) sim.order({sim.now() + 1, 1, Kind::give, {}, Tile::fruit});
  sim.tick();
  CHECK(sim.food().carried == 50);
  CHECK(sim.food().lasts.value_or(0) > 0);
  CHECK(sim.food().lasts.value_or(0) < after + 2 * std::uint64_t{food.presses});
  const auto hash = sim.hash();
  static_cast<void>(sim.food());
  CHECK(sim.hash() == hash);
}

TEST_CASE("a colony that's sent ever deeper loses people, and one that stays near the surface doesn't") {
  const auto left = [](bool deep) {
    constexpr std::uint32_t crowd = 20;
    Sim sim(1);
    const auto column = [&](std::uint32_t number) {
      return (number % 2 == 1 ? 1 : -1) * static_cast<std::int32_t>(8 + 4 * number);
    };
    for (std::uint32_t number = 2; number <= crowd; ++number)
      join(sim, {column(number), core::surface(1, column(number)) - 1});
    sim.tick();
    std::vector<std::int32_t> rooms(crowd + 1);
    std::uint32_t living = crowd;
    for (int i = 0; i < 216000 && (living == crowd || !deep); ++i) { // 3 hours
      for (std::uint32_t number = 1; i % 20 == 0 && number <= crowd; ++number) {
        const auto& person = *sim.person(number);
        if (!person.jobs.empty() || person.doing != Doing::nothing) continue;
        const auto dug = rooms.at(number)++;
        const auto x = column(number) + (deep ? 0 : (number % 2 == 1 ? 84 : -84) * dug);
        const auto y = core::surface(1, x) + (deep ? 30 * dug : 0);
        sim.order({sim.now() + 1, number, Kind::clear, {x, y}, Tile::air, {3, 30}});
      }
      sim.tick();
      if (i % 1200 == 0) living = sim.food().people;
    }
    return living;
  };
  CHECK(left(true) < 20);
  CHECK(left(false) == 20);
}
