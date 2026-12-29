#include <doctest/doctest.h>

#include "generate.hpp"
#include "goals.hpp"
#include "roles.hpp"
#include "sim.hpp"

#include <algorithm>
#include <cstdint>

using core::Point;
using core::Role;
using core::Sim;
using core::Tile;
using Kind = core::Order::Kind;

namespace {

void run(Sim& sim, int ticks) {
  for (int i = 0; i < ticks; ++i) sim.tick();
}

void setRole(Sim& sim, std::uint32_t number, Role role) {
  CHECK(sim.order({.tick = sim.now() + 1, .person = number, .kind = Kind::role, .at = {}, .role = role}));
}

/** So many people at the chest, the first of them builders */
Sim crowd(std::uint64_t seed, std::uint32_t people, std::uint32_t builders) {
  Sim sim(seed);
  for (std::uint32_t i = 1; i < people; ++i) sim.order({1, 0, Kind::join, sim.chestAt()});
  sim.tick();
  for (std::uint32_t i = 1; i <= builders; ++i) setRole(sim, i, Role::builder);
  return sim;
}

bool builds(const Sim& sim, std::uint32_t number) {
  return std::ranges::any_of(sim.person(number)->jobs, &core::Job::isGoal);
}

/** Until something is so, or far too long has gone by */
template <typename Is> void until(Sim& sim, const Is& is) {
  for (int i = 0; i < 30000 && !is(); ++i) sim.tick();
  REQUIRE(is());
}

}

TEST_CASE("ten builders who are told nothing else make a bed for everyone, with no coal, and then stop") {
  for (std::uint64_t seed = 1; seed <= 8; ++seed) {
    CAPTURE(seed);
    auto sim = crowd(seed, 10, 10);
    CHECK(sim.society().people == 10);
    until(sim, [&] { return sim.finished().size() == 10; });
    CHECK(sim.chest().count(Tile::coal) == 0);
    run(sim, 1000); // to tidy up
    CHECK(sim.finished().size() == 10);
    CHECK(sim.society().beds == 10);
    CHECK(sim.society().bedsComing == 0);
    for (std::uint32_t i = 1; i <= 10; ++i) CHECK_FALSE(builds(sim, i));
    const auto homes = sim.finished();
    for (const auto& each : homes) {
      for (const auto& other : homes) {
        if (each.corner == other.corner) continue;
        CHECK((each.corner.x + each.size.wide + 1 < other.corner.x ||
               other.corner.x + other.size.wide + 1 < each.corner.x));
      }
    }
  }
}

TEST_CASE("a few builders make beds for those with no role too, who build nothing") {
  auto sim = crowd(3, 6, 2);
  for (int i = 0; i < 30000 && sim.finished().size() < 6; ++i) {
    sim.tick();
    for (std::uint32_t each = 3; each <= 6; ++each) REQUIRE_FALSE(builds(sim, each));
  }
  CHECK(sim.society().beds == 6);
}

TEST_CASE("nobody starts a home that others are seeing to, whoever told them to") {
  auto sim = crowd(1, 2, 0);
  const Point corner{12, core::surface(1, 12) - 3};
  for (const auto each : {1U, 2U}) // the same one, which is only one bed
    sim.order({sim.now() + 1, each, Kind::home, corner, Tile::earth, {5, 3}});
  sim.tick();
  CHECK(sim.society().beds == 0);
  CHECK(sim.society().bedsComing == 1);
  sim.order({sim.now() + 1, 2, Kind::stop, {}});
  setRole(sim, 2, Role::builder);
  sim.tick();
  CHECK_FALSE(builds(sim, 2));
  until(sim, [&] { return builds(sim, 2); });
  CHECK(sim.society().bedsComing == 2);
  CHECK(sim.person(2)->jobs.back().corner != corner);
  sim.order({sim.now() + 1, 1, Kind::stop, {}});
  sim.tick();
  CHECK(sim.society().bedsComing == 1); // as nobody is on that one now
}

TEST_CASE("one more person has one more home built, and so does a bed that's lost") {
  auto sim = crowd(1, 1, 1);
  until(sim, [&] { return sim.finished().size() == 1 && !builds(sim, 1); });
  run(sim, 200);
  CHECK(sim.finished().size() == 1);
  sim.order({sim.now() + 1, 0, Kind::join, sim.chestAt()});
  until(sim, [&] { return sim.finished().size() == 2 && !builds(sim, 1); });
  const auto bed = sim.land().all(Tile::bed).front();
  sim.land().take(bed.x, bed.y);
  until(sim, [&] { return sim.society().beds == 2; });
}

TEST_CASE("a role stays until it's set again, through a stop and a save, and one there isn't is refused") {
  auto sim = crowd(1, 1, 1);
  sim.order({sim.now() + 1, 1, Kind::stop, {}});
  sim.tick();
  CHECK(sim.person(1)->role == Role::builder);
  until(sim, [&] { return builds(sim, 1); });
  setRole(sim, 1, Role::none);
  sim.tick();
  CHECK(builds(sim, 1)); // what they've started
  sim.order({sim.now() + 1, 1, Kind::stop, {}});
  run(sim, 500);
  CHECK(sim.person(1)->jobs.empty());
  CHECK_FALSE(sim.order(
      {.tick = sim.now() + 1, .person = 1, .kind = Kind::role, .at = {}, .role = static_cast<Role>(9)}));
}

TEST_CASE("told what to do, a builder does that first, and then carries on as a builder") {
  auto sim = crowd(1, 1, 0);
  const Point hole{4, core::surface(1, 4)};
  setRole(sim, 1, Role::builder);
  sim.order({sim.now() + 1, 1, Kind::dig, hole});
  while (sim.land().changedBy(hole.x, hole.y) == 0 && sim.now() < 1000) {
    CHECK_FALSE(builds(sim, 1));
    sim.tick();
  }
  until(sim, [&] { return sim.finished().size() == 1; });
}

TEST_CASE("builders carry on from a save at any tick") {
  auto sim = crowd(2, 4, 3);
  for (int i = 0; i < 120; ++i) {
    auto again = Sim::load(sim.save());
    REQUIRE(again.has_value());
    if (!again) return;
    CHECK(again->society().people == sim.society().people);
    CHECK(again->society().bedsComing == sim.society().bedsComing);
    run(sim, 23); // long enough for anyone idle to choose
    run(*again, 23);
    REQUIRE(again->hash() == sim.hash());
  }
  CHECK(!sim.finished().empty());
}

TEST_CASE("someone idle goes to a free bed near by once they're a little tired, but doesn't eat early") {
  Sim sim(1);
  const auto [x, y] = sim.chestAt();
  for (auto across = x - 2; across <= x + 12; ++across) {
    for (auto up = 0; up < 6; ++up) sim.land().set(across, y - up, Tile::air, 99);
    sim.land().set(across, y + 1, Tile::stone, 99);
  }
  sim.land().put({.what = Tile::bed, .x = x + 6, .y = y, .by = 99});
  sim.land().let(x + 3, y, Tile::fruit, 5);
  const auto& sleep = core::kind(core::Need::tiredness);
  until(sim, [&] { return sim.person(1)->doing == core::Person::Doing::sleeping; });
  CHECK(sim.person(1)->at == Point{x + 6, y});
  CHECK(sim.person(1)->levels.of(core::Need::tiredness, sim.now()) < sleep.presses);
  CHECK(sim.land().lying(x + 3, y, Tile::fruit) == 5);
}

TEST_CASE("someone idle who can't get to the only bed doesn't spend all their time trying") {
  Sim sim(1);
  const auto [x, y] = sim.chestAt();
  for (auto across = x + 5; across <= x + 8; ++across) {
    for (auto down = y - 4; down <= y + 3; ++down) sim.land().set(across, down, Tile::bedrock, 99);
  }
  for (const auto across : {x + 6, x + 7}) sim.land().set(across, y, Tile::air, 99);
  sim.land().put({.what = Tile::bed, .x = x + 6, .y = y, .by = 99});
  until(sim, [&] { return !sim.person(1)->jobs.empty(); });
  int busy = 0;
  for (int i = 0; i < 4000; ++i) {
    sim.tick();
    busy += sim.person(1)->jobs.empty() ? 0 : 1;
  }
  CHECK(busy < 3000);
}
