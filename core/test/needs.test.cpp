#include <doctest/doctest.h>

#include "generate.hpp"
#include "needs.hpp"
#include "sim.hpp"
#include "trees.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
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

/** The same, with every tree gone that anyone could see from near the chest */
std::int32_t treeless(Sim& sim) {
  for (auto x = sim.chestAt().x - 300; x <= sim.chestAt().x + 300; ++x) {
    const auto ground = core::surface(sim.land().from(), x);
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

TEST_CASE("each way to meet a need is better than the next") {
  for (const auto& need : core::needs) {
    CAPTURE(need.name);
    for (std::size_t i = 1; i < need.ways.size(); ++i) {
      CHECK(need.ways[i - 1].eases > need.ways[i].eases);
      CHECK(need.ways[i - 1].downTo < need.ways[i].downTo);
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
  addBed(sim, bed);
  tire(sim);
  CHECK(sim.person(1)->jobs.empty());
  until(sim, [&] { return asleep(sim); });
  CHECK(how(sim) == "bed");
  CHECK(sim.person(1)->at == bed);
  until(sim, [&] { return !asleep(sim) && sim.person(1)->jobs.empty(); });
  CHECK(tired(sim) >= sleep.ways[1].downTo);
  CHECK(tired(sim) <= sleep.ways[1].downTo + 1);
}

TEST_CASE("without one they sleep where they are, never get quite rested, and are tired again sooner") {
  Sim sim(1), better(1);
  addBed(better, {better.chestAt().x + 3, flatten(better)});
  flatten(sim);
  tire(sim);
  tire(better);
  const auto at = sim.person(1)->at;
  nap(sim);
  CHECK(sim.person(1)->at == at);
  CHECK(tired(sim) >= sleep.ways.back().downTo);
  CHECK(tired(sim) <= sleep.ways.back().downTo + 1);
  nap(better);
  tire(sim);
  tire(better);
  CHECK(sim.now() + 4000 < better.now());
}

TEST_CASE("they put off what they're doing to sleep, and then finish it") {
  Sim sim(1);
  const auto row = flatten(sim);
  addBed(sim, {sim.chestAt().x + 6, row});
  tire(sim);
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
  for (int i = 0; i < 5; ++i) join(sim, {x + 1 + i, row});
  std::size_t most = 0;
  bool ground = false;
  for (int i = 0; i < 60000; ++i) {
    sim.tick();
    std::vector<std::int32_t> beds;
    for (std::uint32_t number = 1; number <= 6; ++number) {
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
  addBed(sim, bed);
  tire(sim);
  until(sim, [&] { return !sim.person(1)->jobs.empty(); });
  // Shut in, with no way there any more
  for (const auto x : {sim.person(1)->at.x - 2, sim.person(1)->at.x + 2}) {
    for (auto y = row - 40; y <= row + 3; ++y) sim.land().set(x, y, Tile::bedrock, 99);
  }
  for (auto x = sim.person(1)->at.x - 1; x <= sim.person(1)->at.x + 1; ++x)
    sim.land().set(x, row + 1, Tile::bedrock, 99);
  sim.order({sim.now() + 1, 1, Kind::stop, {}});
  until(sim, [&] { return asleep(sim); });
  CHECK(how(sim) == "ground");
  join(sim, {bed.x + 5, row});
  sim.tick();
  tire(sim, 2);
  until(sim, [&] { return asleep(sim, 2); });
  CHECK(sim.person(2)->at == bed);
}

TEST_CASE("one that's very far away isn't worth going to, and one that can't be got to is given up on") {
  Sim far(1);
  const auto row = flatten(far, 400);
  addBed(far, {far.chestAt().x + 390, row});
  tire(far);
  until(far, [&] { return asleep(far); });
  CHECK(how(far) == "ground");

  Sim shut(1);
  flatten(shut);
  const Point bed{shut.chestAt().x + 10, row};
  addBed(shut, bed);
  for (auto y = row - 2; y <= row + 1; ++y) {
    for (auto x = bed.x - 1; x <= bed.x + 2; ++x) {
      const bool inside = y >= row - 1 && y <= row && x >= bed.x && x <= bed.x + 1;
      if (!inside) shut.land().set(x, y, Tile::bedrock, 99);
    }
  }
  tire(shut);
  const auto before = shut.now();
  until(shut, [&] { return asleep(shut); });
  CHECK(how(shut) == "ground");
  CHECK(shut.now() - before < 120 * core::ticksPerSecond);
}

TEST_CASE("when the bed or the floor goes from under them they notice, and sleep on") {
  Sim sim(1);
  const auto row = flatten(sim);
  const Point bed{sim.chestAt().x + 6, row};
  addBed(sim, bed);
  tire(sim);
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
  sim.order({1, 0, Kind::join, sim.chestAt()});
  const Point corner{12, core::surface(2, 12) - 2};
  for (const auto each : {1U, 2U}) sim.order({2, each, Kind::home, corner, Tile::planks, {6, 2}});
  until(sim, [&] { return !sim.finished().empty(); });
  bool bed = false, house = false;
  for (int i = 0; i < 40000; ++i) {
    sim.tick();
    for (const auto each : {1U, 2U}) {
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
  addBed(sim, bare);
  sim.order({sim.now() + 1, 1, Kind::walk, bare}); // so this one is right where they are
  sim.tick();
  until(sim, [&] { return sim.person(1)->jobs.empty(); });
  CHECK(sim.person(1)->at == bare);
  tire(sim);
  until(sim, [&] { return asleep(sim); });
  CHECK(how(sim) == "house-bed");
  CHECK(sim.person(1)->at == housed);

  // Without its door it's a bed like any other, which they notice
  const auto door = sim.finished().front().door();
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
  addBed(sim, {sim.chestAt().x + 5, row});
  until(sim, [&] { return tired(sim) >= sleep.slowsFrom + 1000; });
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
  CHECK(with * 100 > without * 103);
}

namespace {

constexpr auto hunger = Need::hunger;
constexpr const auto& food = core::kind(hunger);

std::uint32_t hungry(const Sim& sim, std::uint32_t number = 1) {
  return sim.person(number)->levels.of(hunger, sim.now());
}

bool eating(const Sim& sim, std::uint32_t number = 1) { return sim.person(number)->doing == Doing::eating; }

/** What they're eating, or nothing while they aren't */
std::string_view meal(const Sim& sim, std::uint32_t number = 1) {
  return eating(sim, number) ? food.ways[sim.person(number)->jobs.front().way].name : "";
}

/** A tree with fruit on it. Returns where the fruit is. */
Point addTree(Sim& sim, Point foot) {
  for (auto y = foot.y - 3; y <= foot.y; ++y) sim.land().set(foot.x, y, Tile::trunk, 99);
  const auto top = foot.y - 3;
  for (const auto& leaf : core::crown)
    sim.land().set(foot.x + leaf.across, top + leaf.down, Tile::leaves, 99);
  const Point fruit{foot.x + core::fruiting.across, top + core::fruiting.down};
  sim.land().set(fruit.x, fruit.y, Tile::fruit, 99);
  CHECK(sim.fruitOn(foot) == fruit);
  return fruit;
}

}

TEST_CASE("someone hungry picks the fruit of a tree near by, which comes back after a while") {
  Sim sim(1);
  const auto row = treeless(sim);
  const Point foot{sim.chestAt().x + 12, row};
  const auto fruit = addTree(sim, foot);
  until(sim, [&] { return eating(sim); });
  CHECK(meal(sim) == "fruit");
  CHECK(sim.person(1)->at == foot);
  CHECK(sim.fruitOn(foot)); // until they've had it
  until(sim, [&] { return !eating(sim); });
  CHECK(sim.person(1)->jobs.empty());
  CHECK(hungry(sim) == food.ways.front().downTo);
  CHECK(sim.land().front(fruit.x, fruit.y) == Tile::leaves);
  const auto picked = sim.now();
  until(sim, [&] { return sim.fruitOn(foot).has_value(); });
  CHECK(sim.now() - picked >= 5 * 60 * core::ticksPerSecond);
  CHECK(sim.now() - picked <= 7 * 60 * core::ticksPerSecond);
}

TEST_CASE("with no fruit near they find grubs where they are, and are hungry again sooner") {
  Sim sim(1), better(1);
  treeless(sim);
  const auto row = treeless(better);
  addTree(better, {better.chestAt().x + 12, row});
  addTree(sim, {sim.chestAt().x + 58, row}); // which isn't worth it
  const auto at = sim.person(1)->at;
  std::uint64_t again = 0;
  for (auto* each : {&sim, &better}) {
    until(*each, [&] { return eating(*each); });
    until(*each, [&] { return !eating(*each); });
    const auto ate = each->now();
    until(*each, [&] { return hungry(*each) >= food.presses; });
    if (each == &sim) {
      CHECK(each->person(1)->at == at);
      again = each->now() - ate;
    } else {
      CHECK(each->now() - ate > again + 1000);
    }
  }
}

TEST_CASE("the fruit of a tree is for one of them") {
  Sim sim(1);
  const auto row = treeless(sim);
  const auto x = sim.chestAt().x;
  addTree(sim, {x + 10, row});
  addTree(sim, {x + 16, row});
  for (int i = 0; i < 3; ++i) join(sim, {x + 1 + i, row});
  sim.tick();
  int fruit = 0, grubs = 0;
  std::vector<std::string_view> before(5);
  for (int i = 0; i < 30000; ++i) {
    sim.tick();
    std::vector<std::int32_t> trees;
    for (std::uint32_t number = 1; number <= 4; ++number) {
      const auto now = meal(sim, number);
      if (now == "fruit") trees.push_back(sim.person(number)->at.x);
      if (now != before.at(number)) {
        fruit += now == "fruit" ? 1 : 0;
        grubs += now == "grubs" ? 1 : 0;
      }
      before.at(number) = now;
    }
    std::ranges::sort(trees);
    REQUIRE(std::ranges::adjacent_find(trees) == trees.end());
  }
  CHECK(fruit >= 4);
  CHECK(grubs > 0);
}

TEST_CASE("nobody goes to a tree whose ground has been dug away, or keeps on trying to") {
  for (const bool late : {false, true}) {
    CAPTURE(late);
    Sim sim(1);
    const auto row = treeless(sim);
    const Point foot{sim.chestAt().x + 20, row};
    addTree(sim, foot);
    const auto undermine = [&] { sim.land().set(foot.x, row + 1, Tile::air, 99); };
    if (!late) undermine();
    until(sim, [&] { return !sim.person(1)->jobs.empty(); });
    if (late) undermine(); // once they've set off
    for (int i = 0; i < 1000; ++i) sim.tick();
    CHECK(sim.person(1)->jobs.empty());
    CHECK(sim.fruitOn(foot));
    CHECK(hungry(sim) < food.presses);
  }
}

TEST_CASE("a meal that's cut short feeds nobody, and leaves the fruit") {
  Sim sim(1);
  const auto row = treeless(sim);
  const Point foot{sim.chestAt().x + 8, row};
  addTree(sim, foot);
  until(sim, [&] { return eating(sim); });
  for (int i = 0; i < 50; ++i) sim.tick();
  sim.order({sim.now() + 1, 1, Kind::stop, {}});
  sim.tick();
  CHECK(hungry(sim) > food.presses);
  CHECK(sim.fruitOn(foot));
  until(sim, [&] { return eating(sim); }); // from the start
  // And when the tree goes they make do
  for (auto y = foot.y - 3; y <= foot.y; ++y) sim.land().set(foot.x, y, Tile::air, 99);
  until(sim, [&] { return meal(sim) != "fruit"; });
  CHECK(meal(sim) == "grubs");
  CHECK(hungry(sim) > food.presses);
}

TEST_CASE("with two needs pressing they see to both, one after the other, and then get on with their work") {
  Sim sim(1);
  const auto row = treeless(sim);
  const auto x = sim.chestAt().x;
  addTree(sim, {x + 10, row});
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
  const Point foot{sim.chestAt().x + 5, row};
  until(sim, [&] { return tired(sim) >= sleep.slowsFrom + 500 && hungry(sim) >= food.slowsFrom + 500; });
  REQUIRE(sim.person(1)->jobs.empty());
  addTree(sim, foot);
  sim.order({sim.now() + 1, 1, Kind::give, {}, Tile::earth});
  sim.order({sim.now() + 1, 1, Kind::unload, {}});
  for (int i = 0; i < 60; ++i) sim.tick();
  CHECK(meal(sim) == "fruit");
  CHECK(hungry(sim) < food.presses);
}

TEST_CASE("a tree that has just grown has no fruit yet, and one that's cut has none to come") {
  Sim sim(1);
  const auto row = treeless(sim);
  const Point foot{sim.chestAt().x + 10, row};
  sim.land().set(foot.x, row + 1, Tile::earth, 99);
  sim.order({1, 1, Kind::give, {}, Tile::sapling});
  sim.order({1, 1, Kind::place, foot, Tile::sapling});
  until(sim, [&] { return sim.land().front(foot.x, foot.y) == Tile::trunk; });
  CHECK_FALSE(sim.fruitOn(foot));
  until(sim, [&] { return sim.fruitOn(foot).has_value(); });
  const auto fruit = sim.fruitOn(foot).value_or(foot);
  CHECK(sim.land().front(fruit.x, fruit.y) == Tile::fruit);
  sim.order({sim.now() + 1, 1, Kind::dig, foot});
  sim.tick();
  until(sim, [&] { return sim.land().front(foot.x, foot.y) != Tile::trunk; });
  CHECK(sim.land().front(fruit.x, fruit.y) == Tile::air);
}

TEST_CASE("eating, and fruit that's still to come, carry on from a save at any tick") {
  Sim sim(1);
  const auto row = treeless(sim);
  const auto x = sim.chestAt().x;
  for (int i = 0; i < 3; ++i) addTree(sim, {x + 8 + 6 * i, row});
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
