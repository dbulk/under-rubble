#include <doctest/doctest.h>

#include "generate.hpp"
#include "goals.hpp"
#include "roles.hpp"
#include "sim.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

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
    until(sim, [&] { // one may be asleep on the way to one that the others have finished
      for (std::uint32_t i = 1; i <= 10; ++i) {
        if (builds(sim, i)) return false;
      }
      return true;
    });
    run(sim, 1000);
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

TEST_CASE("a home that someone was told to make is the society's, so builders finish it before another") {
  auto sim = crowd(1, 3, 0);
  const Point corner{12, core::surface(1, 12) - 3};
  sim.order({sim.now() + 1, 1, Kind::home, corner, Tile::earth, {8, 3}});
  sim.tick();
  CHECK(sim.society().beds == 0);
  CHECK(sim.society().bedsComing == 1);
  REQUIRE(sim.goals().size() == 1);
  setRole(sim, 2, Role::builder);
  until(sim, [&] { return builds(sim, 2); });
  CHECK(sim.person(2)->jobs.back().corner == corner);
  CHECK(sim.society().bedsComing == 1); // which is still only one bed
  // Nobody is on it for a moment, but it isn't forgotten
  for (const auto each : {1U, 2U}) sim.order({sim.now() + 1, each, Kind::stop, {}});
  sim.tick();
  CHECK(sim.society().bedsComing == 0);
  until(sim, [&] { return builds(sim, 2); });
  CHECK(sim.goals().size() == 1);
  until(sim, [&] { return sim.finished().size() == 1; });
  CHECK(sim.finished().front().corner == corner);
}

TEST_CASE("each builder makes a small home alone, as two would be in each other's way") {
  for (std::uint64_t seed = 1; seed <= 8; ++seed) {
    CAPTURE(seed);
    auto sim = crowd(seed, 4, 2);
    for (int i = 0; i < 30000 && sim.finished().size() < 4; ++i) {
      sim.tick();
      if (!builds(sim, 1) || !builds(sim, 2)) continue;
      REQUIRE(sim.person(1)->jobs.back().corner != sim.person(2)->jobs.back().corner);
    }
    CHECK(sim.finished().size() == 4);
  }
}

namespace {

/** Someone with no role takes something from what's done, by order. Nobody else is told anything. */
void breakInto(Sim& sim, std::uint32_t number, Point at) {
  sim.order({sim.now() + 1, number, Kind::dig, at});
  // They may go through a wall on the way there, so it has to be this that's gone
  until(sim, [&] {
    return !core::kind(sim.land().front(at.x, at.y)).solid && sim.land().thingAt(at.x, at.y) == nullptr;
  });
}

bool allWhole(const Sim& sim) {
  return std::ranges::all_of(sim.goals(),
                             [](const core::Shared& each) { return each.done() && !each.broken; });
}

}

TEST_CASE("a hole in a finished home is closed, and its door and its bed put back, with nobody told to") {
  for (const std::uint64_t seed : {1U, 2U, 3U, 4U, 5U, 7U}) { // in 6 the digger can't get to the wall
    CAPTURE(seed);
    auto sim = crowd(seed, 2, 1);
    until(sim, [&] { return sim.finished().size() == 2 && !builds(sim, 1); });
    const auto goal = sim.finished().front();
    const auto door = goal.openings.front().at;
    const Point wall{door.x > goal.corner.x ? goal.corner.x - 1 : goal.corner.x + goal.size.wide, door.y - 1};
    const Point roof{goal.corner.x + 1, goal.corner.y - 1};
    for (const auto at : {wall, roof}) {
      breakInto(sim, 2, at);
      until(sim, [&] { return allWhole(sim); });
      CHECK(core::kind(sim.land().front(at.x, at.y)).solid);
    }
    breakInto(sim, 2, door);
    CHECK(sim.finished().size() == 1);
    auto again = Sim::load(sim.save());
    REQUIRE(again.has_value());
    if (again) {
      until(*again, [&] { return allWhole(*again); });
      CHECK(again->goals().size() == 2);
    }
    until(sim, [&] { return allWhole(sim); });
    REQUIRE(sim.land().thingAt(door.x, door.y) != nullptr);
    CHECK(sim.land().thingAt(door.x, door.y)->what == Tile::door);
    const auto bed = sim.land().all(Tile::bed).front();
    breakInto(sim, 2, {bed.x, bed.y});
    until(sim, [&] { return allWhole(sim); });
    CHECK(sim.society().beds == 2);
    CHECK(sim.goals().size() == 2); // and no new home in place of any of it
  }
}

TEST_CASE("nobody mends a home unless they're a builder") {
  auto sim = crowd(1, 2, 1);
  until(sim, [&] { return sim.finished().size() == 2 && !builds(sim, 1); });
  setRole(sim, 1, Role::none);
  breakInto(sim, 2, sim.finished().front().openings.front().at);
  run(sim, 3000);
  CHECK_FALSE(allWhole(sim));
}

TEST_CASE("a home that's to be cleared away with its walls isn't mended") {
  auto sim = crowd(1, 1, 1);
  until(sim, [&] { return sim.finished().size() == 1 && !builds(sim, 1); });
  const auto [x, y] = sim.finished().front().corner;
  const auto [wide, tall] = sim.finished().front().size;
  sim.order({sim.now() + 1, 1, Kind::clear, {x, y}, Tile::air, {wide, tall}}); // only its inside
  sim.tick();
  CHECK(sim.goals().size() == 1);
  sim.order({sim.now() + 1, 1, Kind::clear, {x - 1, y - 1}, Tile::air, {wide + 2, tall + 1}});
  sim.tick();
  CHECK(sim.goals().empty());
}

TEST_CASE("a new goal takes the place of one it can't be with, and not of one it can") {
  auto sim = crowd(1, 1, 0);
  const auto row = core::surface(1, 12) + 10;
  const auto ask = [&](Kind kind, Point corner, core::Size size) {
    sim.order({sim.now() + 1, 1, kind, corner, Tile::earth, size});
    sim.tick();
    return sim.goals().size();
  };
  CHECK(ask(Kind::build, {12, row}, {5, 3}) == 1);
  CHECK(ask(Kind::home, {12, row}, {5, 3}) == 2);     // the same room, with more in it
  CHECK(ask(Kind::home, {12, row + 4}, {5, 3}) == 3); // whose roof is the other's floor
  CHECK(ask(Kind::home, {14, row + 1}, {5, 3}) == 1);
}

namespace {

/** An order to make a house, and until it's done */
void makeHouse(Sim& sim, Point corner, core::Size size) {
  sim.order({sim.now() + 1, 1, Kind::house, corner, Tile::earth, size});
  until(sim, [&] { return sim.finished().size() == 2 && !builds(sim, 1); });
}

}

TEST_CASE("a house is two parts, which are joined at a hatch that both have") {
  auto sim = crowd(1, 1, 0);
  const core::Size size{5, 6};
  const Point corner{12, core::surface(1, 12) - size.tall};
  sim.order({sim.now() + 1, 1, Kind::house, corner, Tile::earth, size});
  const auto [why, door, hatch] = sim.preview({sim.now() + 1, 1, Kind::house, corner, Tile::earth, size});
  sim.tick();
  REQUIRE(sim.goals().size() == 2);
  const auto& lower = sim.goals().front().goal;
  const auto& upper = sim.goals().back().goal;
  CHECK(lower.kind == core::Job::Kind::hall);
  CHECK(upper.kind == core::Job::Kind::home);
  CHECK(upper.corner == corner);
  CHECK(upper.size.tall == 2);
  CHECK(lower.corner == Point{corner.x, corner.y + 3}); // with a row between them
  CHECK(lower.size.tall == 3);
  REQUIRE(door);
  REQUIRE(hatch);
  if (!door || !hatch) return;
  CHECK(lower.openings == std::vector<core::Opening>{{Tile::door, *door}, {Tile::hatch, *hatch}});
  CHECK(upper.openings == std::vector<core::Opening>{{Tile::hatch, *hatch}});
  CHECK_FALSE(lower.clashes(upper));
  // A room with no hatch in its roof shuts the one in the floor over it, so it takes the place of both
  sim.order({sim.now() + 1, 1, Kind::build, lower.corner, Tile::earth, lower.size});
  sim.tick();
  CHECK(sim.goals().size() == 1);
}

TEST_CASE("a house with its door gone has a floor that's broken, and one that's still a home") {
  auto sim = crowd(1, 2, 0);
  const core::Size size{5, 5};
  const Point corner{12, core::surface(1, 12) - size.tall};
  makeHouse(sim, corner, size);
  const auto door = sim.goals().front().goal.openings.front().at;
  breakInto(sim, 2, door);
  REQUIRE(sim.finished().size() == 1);
  CHECK(sim.finished().front().kind == core::Job::Kind::home);
  CHECK_FALSE(sim.goals().back().broken);
  setRole(sim, 1, Role::builder);
  until(sim, [&] { return allWhole(sim); });
  CHECK(sim.goals().size() == 2);
  CHECK(sim.land().thingAt(door.x, door.y) != nullptr);
}

TEST_CASE("a hatch that's lost breaks both floors, and is put back once") {
  auto sim = crowd(1, 1, 0);
  const core::Size size{5, 5};
  const Point corner{12, core::surface(1, 12) - size.tall};
  makeHouse(sim, corner, size);
  const auto hatch = sim.goals().back().goal.openings.front().at;
  sim.land().set(hatch.x, hatch.y, Tile::air, 1);
  sim.tick();
  for (const auto& each : sim.goals()) CHECK(each.broken);
  CHECK(sim.finished().size() == 2); // as they can still be slept in
  setRole(sim, 1, Role::builder);
  until(sim, [&] { return allWhole(sim); });
  CHECK(sim.land().front(hatch.x, hatch.y) == Tile::hatch);
}

TEST_CASE("builders finish a house that was left, from the bottom up") {
  for (std::uint64_t seed = 1; seed <= 4; ++seed) {
    CAPTURE(seed);
    auto sim = crowd(seed, 2, 0);
    const core::Size size{4, 5};
    const Point corner{12, core::surface(seed, 12) - size.tall};
    sim.order({sim.now() + 1, 1, Kind::house, corner, Tile::earth, size});
    sim.tick();
    sim.order({sim.now() + 1, 1, Kind::stop, {}});
    for (const auto each : {1U, 2U}) setRole(sim, each, Role::builder);
    until(sim, [&] {
      const auto& goals = sim.goals();
      REQUIRE((goals[0].done() || !goals[1].done()));
      return goals[0].done() && goals[1].done();
    });
    CHECK(sim.roomAt(corner).has_value());
  }
}

TEST_CASE("a stone home with no stone in the chest is left until there's some, and an earth one made") {
  auto sim = crowd(1, 2, 0);
  const Point corner{12, core::surface(1, 12) - 3};
  sim.order({sim.now() + 1, 2, Kind::home, corner, Tile::stone, {4, 3}});
  sim.tick();
  sim.order({sim.now() + 1, 2, Kind::stop, {}});
  setRole(sim, 1, Role::builder);
  until(sim, [&] { return sim.finished().size() == 2; });
  for (const auto& each : sim.finished()) CHECK(each.material == Tile::earth);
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
