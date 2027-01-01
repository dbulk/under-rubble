#include <doctest/doctest.h>

#include "crops.hpp"
#include "generate.hpp"
#include "goals.hpp"
#include "paths.hpp"
#include "roles.hpp"
#include "sim.hpp"
#include "trees.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <ranges>
#include <set>
#include <tuple>
#include <utility>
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
  for (int i = 0; i < 60000 && !is(); ++i) sim.tick();
  REQUIRE(is());
}

std::vector<core::Job> partsOf(const Sim& sim, core::Job::Kind kind) {
  std::vector<core::Job> found;
  for (const auto& each : sim.goals()) {
    if (each.goal.kind == kind) found.push_back(each.goal);
  }
  return found;
}

/** Until there's a bed for everyone. Builders never stop by themselves, so then they lose their role, and
 * finish what they're on. */
void untilHoused(Sim& sim, std::uint32_t people) {
  until(sim, [&] { return sim.society().beds >= people; });
  for (std::uint32_t i = 1; i <= people; ++i) {
    if (sim.person(i)->role == Role::builder) setRole(sim, i, Role::none);
  }
  until(sim, [&] {
    for (std::uint32_t i = 1; i <= people; ++i) {
      if (builds(sim, i)) return false;
    }
    return true;
  });
}

/** Whether there's a way between two places that's open already */
bool leads(Sim& sim, Point from, Point to) {
  core::Search search;
  return search.find(sim.land(), from, to, [to](Point at) { return at == to; }).has_value();
}

}

TEST_CASE("builders build whether or not anyone needs it, with no coal, and always have something to do") {
  for (std::uint64_t seed = 1; seed <= 4; ++seed) {
    CAPTURE(seed);
    auto sim = crowd(seed, 10, 10);
    CHECK(sim.society().people == 10);
    until(sim, [&] { return sim.society().beds >= 15; });
    CHECK(sim.chest().count(Tile::coal) == 0);
    int idle = 0;
    for (int i = 0; i < 2000; ++i) {
      sim.tick();
      for (std::uint32_t each = 1; each <= 10; ++each) idle += sim.person(each)->jobs.empty() ? 1 : 0;
    }
    CHECK(idle < 2000); // a tenth of their time
    CHECK(partsOf(sim, core::Job::Kind::home).size() > 15);
  }
}

TEST_CASE("builders far from the chest start a town where they are, and those near it join one") {
  Sim sim(1);
  for (const auto x : {600, 604, 608, 612, 616, 620})
    sim.order({1, 0, Kind::join, {x, core::surface(1, x) - 1}});
  sim.tick();
  for (std::uint32_t i = 2; i <= 7; ++i) setRole(sim, i, Role::builder);
  until(sim, [&] { return sim.society().beds >= 4; });
  for (const auto& each : partsOf(sim, core::Job::Kind::hall)) CHECK(std::abs(each.corner.x - 610) < 200);
}

TEST_CASE(
    "a builder far from the chest with a full bag drops the stone there, and doesn't walk back with it") {
  Sim sim(1);
  sim.order({1, 0, Kind::join, {600, core::surface(1, 600) - 1}});
  for (int i = 0; i < 8; ++i) sim.order({2, 2, Kind::give, {}, Tile::stone});
  sim.tick();
  sim.tick();
  REQUIRE(sim.person(2)->carried.count(Tile::stone) == 80);
  setRole(sim, 2, Role::builder);
  for (int i = 0; i < 60000 && partsOf(sim, core::Job::Kind::home).empty(); ++i) {
    sim.tick();
    REQUIRE(sim.person(2)->at.x > 200);
  }
  CHECK(!partsOf(sim, core::Job::Kind::home).empty()); // so the floor on the ground is done
  CHECK(sim.person(2)->carried.count(Tile::stone) < 80);
  CHECK(sim.chest().count(Tile::stone) == 0);
}

TEST_CASE("a few builders make beds for those with no role too, who build nothing") {
  auto sim = crowd(3, 6, 2);
  for (int i = 0; i < 60000 && sim.society().beds < 6; ++i) {
    sim.tick();
    for (std::uint32_t each = 3; each <= 6; ++each) REQUIRE_FALSE(builds(sim, each));
  }
  CHECK(sim.society().beds == 6);
}

TEST_CASE("thirty people make a town of single towers, apart from each other, with a way to every bed") {
  auto sim = crowd(1, 30, 30);
  untilHoused(sim, 30);
  using Part = core::Job::Kind;
  const auto homes = partsOf(sim, Part::home);
  auto halls = partsOf(sim, Part::hall);
  CHECK(homes.size() >= 30);
  CHECK(halls.size() < homes.size());
  for (const auto& hall : halls) {
    CHECK(std::ranges::count(hall.openings, Tile::door, &core::Opening::what) == 2);
    CHECK(std::ranges::count(hall.openings, Tile::hatch, &core::Opening::what) == 1);
  }
  for (const auto& home : homes) {
    CHECK(std::ranges::count(home.openings, Tile::hatch, &core::Opening::what) == 2);
    CHECK(home.openings.size() == 2); // so the only way is by the ladders inside
    const auto floorUnder = [&](const core::Job& each) {
      return each.corner == Point{home.corner.x, home.corner.y + home.size.tall + 1};
    };
    CHECK((std::ranges::any_of(homes, floorUnder) || std::ranges::any_of(halls, floorUnder)));
  }
  std::ranges::sort(halls, {}, [](const core::Job& each) { return each.corner.x; });
  // 4 columns at least between their walls
  for (std::size_t i = 1; i < halls.size(); ++i)
    CHECK(halls[i].corner.x - (halls[i - 1].corner.x + halls[i - 1].size.wide) >= 4 + 2);
  // From outside its own door, as there may be a bare wall to climb between one tower's ground and the next
  for (const auto& bed : sim.land().all(Tile::bed)) {
    const auto under = std::ranges::find_if(halls, [&](const core::Job& hall) {
      return bed.x >= hall.corner.x && bed.x < hall.corner.x + hall.size.wide;
    });
    REQUIRE(under != halls.end());
    CHECK(leads(sim, {under->corner.x - 2, under->corner.y + under->size.tall - 1}, {bed.x, bed.y}));
  }
}

TEST_CASE("towers differ from place to place, but not from floor to floor") {
  std::set<std::int32_t> widths, heights;
  std::set<Tile> materials;
  for (std::uint64_t seed = 1; seed <= 4; ++seed) {
    CAPTURE(seed);
    auto sim = crowd(seed, 30, 10);
    untilHoused(sim, 30);
    std::map<std::int32_t, core::Job> lowest;
    for (const auto& hall : partsOf(sim, core::Job::Kind::hall)) lowest.emplace(hall.corner.x, hall);
    for (const auto& home : partsOf(sim, core::Job::Kind::home)) {
      REQUIRE(lowest.contains(home.corner.x));
      const auto& hall = lowest.at(home.corner.x);
      CHECK(home.size == hall.size);
      CHECK(home.material == hall.material);
      CHECK(home.size.wide >= 3);
      CHECK(home.size.wide <= 7);
      CHECK(home.size.tall >= 3);
      CHECK(home.size.tall <= 4);
      widths.insert(home.size.wide);
      heights.insert(home.size.tall);
      materials.insert(home.material);
    }
  }
  CHECK(widths.size() >= 4);
  CHECK(heights.size() == 2);
  // Nobody mines, so there's no stone to build with, and nobody waits for it
  CHECK(materials == std::set{Tile::earth, Tile::planks});
}

TEST_CASE("towers that are meant to be of stone are, once there's enough of it in the chest") {
  bool any = false;
  for (std::uint64_t seed = 1; seed <= 4; ++seed) {
    CAPTURE(seed);
    auto sim = crowd(seed, 10, 5);
    for (auto i = 0; i < 60; ++i) {
      sim.order({sim.now() + 1, 10, Kind::give, {}, Tile::stone});
      sim.order({sim.now() + 1, 10, Kind::unload, {}});
      run(sim, 20);
    }
    untilHoused(sim, 10);
    for (const auto& home : partsOf(sim, core::Job::Kind::home)) any |= home.material == Tile::stone;
  }
  CHECK(any);
}

TEST_CASE("a town has next to nothing around it that isn't part of it, and keeps its ladders") {
  auto sim = crowd(2, 30, 30);
  untilHoused(sim, 30);
  run(sim, 6000);
  const auto isPart = [&](Point at) {
    return std::ranges::any_of(sim.goals(), [at](const core::Shared& each) {
      const auto& [corner, size] = std::tie(each.goal.corner, each.goal.size);
      // With the ground that was made level for it, and a step outside its doors
      const bool ground = each.goal.kind == core::Job::Kind::hall && at.y >= corner.y + size.tall &&
                          at.x >= corner.x - 2 && at.x < corner.x + size.wide + 2;
      return ground || each.goal.covers(at);
    });
  };
  int strays = 0;
  const auto chest = sim.chestAt();
  for (auto x = chest.x - 100; x <= chest.x + 100; ++x) {
    for (auto y = chest.y - 60; y <= chest.y + 30; ++y) {
      const auto what = sim.land().front(x, y);
      const bool put = what == Tile::ladder || (core::kind(what).solid && what != Tile::trunk);
      if (put && sim.land().changedBy(x, y) != 0 && sim.land().back(x, y) == Tile::air && !isPart({x, y}))
        ++strays;
    }
  }
  CHECK(strays <= 20); // where it was over 90, a few in each gap between towers of different heights
  for (const auto& hall : partsOf(sim, core::Job::Kind::hall)) {
    const auto hatch = std::ranges::find(hall.openings, Tile::hatch, &core::Opening::what);
    for (auto down = 0; down < hall.size.tall; ++down)
      CHECK(sim.land().front(hatch->at.x, hall.corner.y + down) == Tile::ladder);
  }
}

TEST_CASE("a tower goes up only once the floor under it is done, and several build the same floor") {
  auto sim = crowd(2, 12, 12);
  bool together = false;
  std::size_t seen = 0;
  for (int i = 0; i < 20000; ++i) {
    sim.tick();
    std::vector<Point> theirs;
    for (std::uint32_t each = 1; each <= 12; ++each) {
      const auto& jobs = sim.person(each)->jobs;
      const auto job =
          std::ranges::find_if(jobs, [](const core::Job& its) { return its.kind == core::Job::Kind::home; });
      if (job == jobs.end() || job->part == core::Job::Part::step) continue;
      together |= std::ranges::contains(theirs, job->corner);
      theirs.push_back(job->corner);
    }
    for (; seen < sim.goals().size(); ++seen) {
      const auto& home = sim.goals()[seen].goal;
      if (home.kind != core::Job::Kind::home) continue;
      REQUIRE(std::ranges::any_of(sim.goals(), [&](const core::Shared& each) {
        return each.goal.corner == Point{home.corner.x, home.corner.y + home.size.tall + 1} && each.done();
      }));
    }
  }
  CHECK(together);
}

namespace {

/** How far the ground in a tower's place is from level, by what stands in each column */
bool isLevel(Sim& sim, const core::Job& site) {
  for (auto x = site.corner.x; x < site.corner.x + site.size.wide; ++x) {
    if (!core::blocked(sim.land(), {x, site.corner.y + 1})) return false;
    for (auto up = 0; up < 8; ++up) {
      if (core::blocked(sim.land(), {x, site.corner.y - up})) return false;
    }
  }
  return true;
}

}

TEST_CASE("a builder claims uneven ground for a tower, digs off what's high and fills what's low") {
  bool dug = false, filled = false;
  for (std::uint64_t seed = 1; seed <= 4; ++seed) {
    CAPTURE(seed);
    auto sim = crowd(seed, 1, 1);
    until(sim, [&] { return !partsOf(sim, core::Job::Kind::level).empty(); });
    const auto site = partsOf(sim, core::Job::Kind::level).front();
    CHECK(site.size.tall == 1);
    for (auto x = site.corner.x; x < site.corner.x + site.size.wide; ++x) {
      dug |= core::blocked(sim.land(), {x, site.corner.y});
      filled |= !core::blocked(sim.land(), {x, site.corner.y + 1});
    }
    CHECK(partsOf(sim, core::Job::Kind::hall).empty()); // which waits for it
    until(sim, [&] { return !sim.finished().empty(); });
    CHECK(isLevel(sim, site));
    // Then the ground floor takes its place
    until(sim, [&] { return !partsOf(sim, core::Job::Kind::hall).empty(); });
    CHECK(partsOf(sim, core::Job::Kind::level).empty());
    const auto hall = partsOf(sim, core::Job::Kind::hall).front();
    CHECK(hall.corner.x == site.corner.x + 2);
    CHECK(hall.corner.y + hall.size.tall - 1 == site.corner.y);
  }
  CHECK(dug);
  CHECK(filled);
}

TEST_CASE("farmers keep off ground that's claimed for a tower, before anything stands on it") {
  for (std::uint64_t seed = 1; seed <= 3; ++seed) {
    CAPTURE(seed);
    auto sim = crowd(seed, 16, 6);
    for (std::uint32_t i = 7; i <= 16; ++i) setRole(sim, i, Role::farmer);
    bool both = false;
    for (int i = 0; i < 12000; ++i) {
      sim.tick();
      if (i % 20 != 0) continue;
      const auto fields = partsOf(sim, core::Job::Kind::field);
      for (const auto& site : partsOf(sim, core::Job::Kind::level)) {
        for (const auto& field : fields) {
          both = true;
          REQUIRE((field.corner.x >= site.corner.x + site.size.wide ||
                   site.corner.x >= field.corner.x + field.size.wide));
        }
      }
    }
    CHECK(both);
  }
}

TEST_CASE("leveling carries on from a save at any tick") {
  auto sim = crowd(3, 4, 4);
  until(sim, [&] { return !partsOf(sim, core::Job::Kind::level).empty(); });
  for (int i = 0; i < 60 && !partsOf(sim, core::Job::Kind::level).empty(); ++i) {
    auto again = Sim::load(sim.save());
    REQUIRE(again.has_value());
    if (!again) return;
    run(sim, 11);
    run(*again, 11);
    REQUIRE(again->hash() == sim.hash());
  }
}

TEST_CASE("nothing is planted where a tower is to go") {
  auto sim = crowd(1, 1, 1);
  until(sim, [&] { return !sim.finished().empty(); }); // the ground is level
  setRole(sim, 1, Role::none);
  sim.order({sim.now() + 1, 1, Kind::stop, {}});
  run(sim, 2);
  const auto sites = partsOf(sim, core::Job::Kind::level);
  REQUIRE(sites.size() == 1);
  const Point spot{sites.front().corner.x + 4, sites.front().corner.y};
  sim.land().set(spot.x, spot.y + 1, Tile::earth, 99);
  sim.order({sim.now() + 1, 1, Kind::give, {}, Tile::fruit});
  sim.order({sim.now() + 1, 1, Kind::place, spot, Tile::fruit});
  run(sim, 400);
  CHECK(sim.land().front(spot.x, spot.y) == Tile::air);
}

TEST_CASE("someone on a long way to bed eats what they carry, and doesn't starve with it") {
  Sim sim(1);
  const auto [x, y] = sim.chestAt();
  // A bed in sight, with rock in between that takes very long to dig by hand
  for (auto across = x - 12; across <= x + 24; ++across) {
    for (auto down = y - 12; down <= y + 12; ++down) {
      const bool room = std::abs(across - x) <= 2 && down <= y && down >= y - 2;
      const bool bed = (across == x + 20 || across == x + 21) && down == y;
      sim.land().set(across, down, room || bed ? Tile::air : Tile::granite, 99);
    }
  }
  sim.land().put({.what = Tile::bed, .x = x + 20, .y = y, .by = 99});
  sim.order({1, 1, Kind::give, {}, Tile::fruit});
  const auto& hunger = core::kind(core::Need::hunger);
  bool dug = false;
  for (int i = 0; i < 30000; ++i) {
    sim.tick();
    const auto& person = *sim.person(1);
    REQUIRE(person.alive());
    dug |= !person.jobs.empty() && person.jobs.front().kind == core::Job::Kind::sleep &&
           person.doing == core::Person::Doing::digging;
    if (person.carried.has(Tile::fruit))
      REQUIRE(person.levels.of(core::Need::hunger, sim.now()) < hunger.presses + 1000);
  }
  CHECK(dug);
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
    untilHoused(sim, 2);
    const auto all = sim.goals().size();
    const auto beds = sim.society().beds;
    const auto mend = [](Sim& its) {
      setRole(its, 1, Role::builder);
      until(its, [&] { return allWhole(its); });
      setRole(its, 1, Role::none);
      its.tick();
    };
    mend(sim);
    const auto goal = partsOf(sim, core::Job::Kind::hall).front();
    const auto door = goal.openings.front().at;
    const Point wall{door.x, door.y - 2}; // over the door
    const Point roof{goal.corner.x + 1, goal.corner.y - 1};
    for (const auto at : {wall, roof}) {
      breakInto(sim, 2, at);
      mend(sim);
      CHECK(core::kind(sim.land().front(at.x, at.y)).solid);
    }
    breakInto(sim, 2, door);
    CHECK(sim.finished().size() == all - 1);
    auto again = Sim::load(sim.save());
    REQUIRE(again.has_value());
    if (again) {
      mend(*again);
      CHECK(again->goals().size() == all);
    }
    mend(sim);
    REQUIRE(sim.land().thingAt(door.x, door.y) != nullptr);
    CHECK(sim.land().thingAt(door.x, door.y)->what == Tile::door);
    const auto bed = sim.land().all(Tile::bed).front();
    breakInto(sim, 2, {bed.x, bed.y});
    mend(sim);
    CHECK(sim.society().beds == beds);
    CHECK(sim.goals().size() == all); // and no new home in place of any of it
  }
}

TEST_CASE("nobody mends a home unless they're a builder") {
  auto sim = crowd(1, 2, 1);
  untilHoused(sim, 2);
  setRole(sim, 1, Role::none);
  breakInto(sim, 2, sim.finished().front().openings.front().at);
  run(sim, 3000);
  CHECK_FALSE(allWhole(sim));
}

TEST_CASE("a tower that's to be cleared away with its walls isn't mended") {
  using Part = core::Job::Kind;
  auto sim = crowd(1, 1, 1);
  untilHoused(sim, 1);
  const auto home = partsOf(sim, Part::home).front();
  const auto [x, y] = home.corner;
  const auto [wide, tall] = home.size;
  sim.order({sim.now() + 1, 1, Kind::clear, {x, y}, Tile::air, {wide, tall}}); // only its inside
  sim.tick();
  CHECK(partsOf(sim, Part::home).size() == 1);
  // Its two floors, with the roof and what's between them
  sim.order({sim.now() + 1, 1, Kind::clear, {x - 1, y - 1}, Tile::air, {wide + 2, 2 * (tall + 1)}});
  sim.tick();
  CHECK(partsOf(sim, Part::home).empty());
  CHECK(std::ranges::none_of(partsOf(sim, Part::hall),
                             [x](const core::Job& hall) { return hall.corner.x == x; }));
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
  until(sim, [&] { return sim.society().beds == 2; });
  for (const auto& each : sim.finished()) CHECK(each.material != Tile::stone);
  CHECK_FALSE(sim.goals().front().done());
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

namespace {

/** So many people at the chest, all of them miners but the first few, who are builders */
Sim miners(std::uint64_t seed, std::uint32_t people, std::uint32_t builders = 0) {
  auto sim = crowd(seed, people, builders);
  for (auto i = builders + 1; i <= people; ++i) setRole(sim, i, Role::miner);
  return sim;
}

std::vector<core::Job> doneOf(const Sim& sim, core::Job::Kind kind) {
  std::vector<core::Job> found;
  for (const auto& goal : sim.finished()) {
    if (goal.kind == kind) found.push_back(goal);
  }
  return found;
}

}

TEST_CASE("miners make a shaft with ladders all the way and level tunnels off it, and bring some of all") {
  using enum core::Job::Kind;
  for (std::uint64_t seed = 1; seed <= 3; ++seed) {
    CAPTURE(seed);
    auto sim = miners(seed, 8);
    run(sim, 24000);
    CHECK(sim.society().people == 8);
    for (const auto what : {Tile::stone, Tile::coal, Tile::copper}) {
      CAPTURE(core::kind(what).name);
      CHECK(sim.chest().count(what) > 0);
    }
    const auto shafts = doneOf(sim, shaft), tunnels = doneOf(sim, tunnel);
    CHECK(shafts.size() >= 4);
    CHECK(tunnels.size() >= 4);
    for (const auto& each : shafts) {
      for (auto y = each.corner.y; y < each.corner.y + each.size.tall; ++y)
        CHECK(sim.land().front(each.corner.x, y) == Tile::ladder);
    }
    // Someone may have just dug through one, but they're soon mended
    const auto open = [&] {
      return std::ranges::all_of(doneOf(sim, tunnel), [&](const core::Job& each) {
        const Point end{each.corner.x + each.size.wide - 1, each.corner.y + each.size.tall - 1};
        return leads(sim, sim.chestAt(), end);
      });
    };
    for (int i = 0; i < 100 && !open(); ++i) run(sim, 50);
    CHECK(open());
  }
}

TEST_CASE("nobody digs the top of a shaft and fills it in again as the floor of the tunnel over it") {
  for (std::uint64_t seed = 1; seed <= 3; ++seed) {
    CAPTURE(seed);
    auto sim = miners(seed, 8);
    std::map<std::pair<std::int32_t, std::int32_t>, int> digs;
    for (int i = 0; i < 24000; ++i) {
      sim.tick();
      for (std::uint32_t number = 1; number <= 8; ++number) {
        const auto& person = *sim.person(number);
        const bool earth = sim.land().front(person.to.x, person.to.y) == Tile::earth;
        if (person.doing == core::Person::Doing::digging && person.start == sim.now() && earth)
          ++digs[{person.to.x, person.to.y}];
      }
    }
    REQUIRE_FALSE(digs.empty());
    CHECK(std::ranges::max(digs | std::views::values) <= 5);
  }
}

TEST_CASE("a rung that's lost from the shaft is put back by whichever miner is free") {
  auto sim = miners(1, 4);
  until(sim, [&] { return !doneOf(sim, core::Job::Kind::shaft).empty(); });
  const auto top = doneOf(sim, core::Job::Kind::shaft).front().corner;
  const Point rung{top.x, top.y + 3};
  sim.land().set(rung.x, rung.y, Tile::air, 99);
  until(sim, [&] { return sim.land().front(rung.x, rung.y) == Tile::ladder; });
}

TEST_CASE("steps go down or up a tile in each column, away from where they start") {
  const auto steps = [](Point from) {
    return core::Job{.kind = core::Job::Kind::steps,
                     .at = {10, 20},
                     .material = Tile::earth,
                     .corner = {10, 20},
                     .size = {4, 6},
                     .openings = {{Tile::air, from}}};
  };
  const auto down = steps({9, 21}), up = steps({9, 26}), left = steps({14, 21});
  for (std::int32_t i = 0; i < 4; ++i) {
    CHECK(down.footIn(10 + i) == 22 + i);
    CHECK(up.footIn(10 + i) == 25 - i);
    CHECK(left.footIn(13 - i) == 22 + i);
  }
  CHECK(down.keeps({10, 23}));
  CHECK_FALSE(down.keeps({10, 22}));
}

TEST_CASE("miners carry on from a save at any tick") {
  auto sim = miners(2, 5, 1);
  run(sim, 6000);
  for (int i = 0; i < 40; ++i) {
    auto again = Sim::load(sim.save());
    REQUIRE(again.has_value());
    if (!again) return;
    run(*again, 53);
    run(sim, 53);
    REQUIRE(again->hash() == sim.hash());
  }
}

TEST_CASE("the town goes around a field") {
  for (std::uint64_t seed = 1; seed <= 3; ++seed) {
    CAPTURE(seed);
    auto sim = crowd(seed, 8, 4);
    // Where the first tower would go
    const Point corner{7, core::surface(seed, 7) - 1};
    sim.order({sim.now() + 1, 8, Kind::give, {}, Tile::grain});
    sim.order({sim.now() + 1, 8, Kind::field, corner, Tile::air, {6, 1}});
    untilHoused(sim, 8);
    const auto fields = partsOf(sim, core::Job::Kind::field);
    REQUIRE(fields.size() == 1);
    for (const auto& each : sim.goals()) CHECK_FALSE(each.goal.clashes(fields.front()));
    // Someone may have dug through an end of it from below, as through a wall
    int growing = 0;
    for (auto x = corner.x; x < corner.x + 6; ++x) {
      const auto there = sim.land().front(x, corner.y);
      growing += there == Tile::sprout || there == Tile::grain ? 1 : 0;
    }
    CHECK(growing >= 5);
  }
}

namespace {

/** So many people at the chest: 5 builders, then farmers, and miners for the rest */
Sim farmers(std::uint64_t seed, std::uint32_t people, std::uint32_t count) {
  auto sim = crowd(seed, people, 5);
  for (std::uint32_t i = 6; i <= people; ++i) setRole(sim, i, i <= 5 + count ? Role::farmer : Role::miner);
  return sim;
}

std::uint32_t columnsIn(const std::vector<core::Job>& fields) {
  std::uint32_t count = 0;
  for (const auto& each : fields) count += static_cast<std::uint32_t>(each.size.wide);
  return count;
}

}

TEST_CASE("farmers add fields 4 to 8 wide, and go on however many people there are to feed") {
  std::set<std::int32_t> widths;
  for (std::uint64_t seed = 1; seed <= 3; ++seed) {
    CAPTURE(seed);
    auto sim = crowd(seed, 6, 0);
    for (const auto each : {1U, 2U, 3U}) setRole(sim, each, Role::farmer);
    until(sim, [&] { return columnsIn(partsOf(sim, core::Job::Kind::field)) >= 40; }); // for 60 or so
    const auto fields = partsOf(sim, core::Job::Kind::field);
    for (const auto& field : fields) {
      widths.insert(field.size.wide);
      CHECK(field.size.wide >= 4);
      CHECK(field.size.wide <= 8);
      for (const auto& each : sim.goals()) CHECK_FALSE(each.goal.clashes(field));
    }
    CHECK(sim.society().people == 6);
  }
  CHECK(widths.size() >= 3);
}

TEST_CASE("farmers make uneven ground level for a field, by digging and filling, and then plant it") {
  bool dug = false, filled = false;
  int made = 0;
  for (std::uint64_t seed = 1; seed <= 6; ++seed) {
    CAPTURE(seed);
    auto sim = crowd(seed, 4, 0);
    for (std::uint32_t i = 1; i <= 4; ++i) setRole(sim, i, Role::farmer);
    std::set<std::pair<std::int32_t, std::int32_t>> seen;
    std::vector<core::Job> uneven;
    const auto look = [&] {
      for (const auto& field : partsOf(sim, core::Job::Kind::field)) {
        const auto [x, y] = field.corner;
        if (!seen.emplace(x, y).second) continue;
        bool high = false, low = false;
        for (auto across = x; across < x + field.size.wide; ++across) {
          high |= core::blocked(sim.land(), {across, y - 1});
          low |= !core::blocked(sim.land(), {across, y + 2});
        }
        dug |= high;
        filled |= low;
        if (high || low) uneven.push_back(field);
      }
      return !uneven.empty();
    };
    for (int i = 0; i < 36000 && !look(); ++i) sim.tick();
    if (uneven.empty()) continue; // they've found enough that's level
    ++made;
    const auto field = uneven.front();
    until(sim, [&] {
      return std::ranges::any_of(sim.goals(),
                                 [&](const auto& each) { return each.goal.isSame(field) && each.done(); });
    });
    CHECK(isLevel(sim, field));
    for (auto x = field.corner.x; x < field.corner.x + field.size.wide; ++x)
      CHECK(sim.land().front(x, field.corner.y + 1) == Tile::earth);
  }
  CHECK(made >= 2);
  CHECK(dug);
  CHECK(filled);
}

TEST_CASE("a field can be told to go where there's a deep hole, which is filled from the bottom up") {
  auto sim = crowd(1, 1, 0);
  const Point at{12, core::surface(1, 12) - 1};
  for (auto x = at.x; x < at.x + 4; ++x) {
    for (auto down = 1; down <= 5; ++down) sim.land().set(x, at.y + down, Tile::air, 99);
  }
  sim.order({sim.now() + 1, 1, Kind::give, {}, Tile::grain});
  sim.order({sim.now() + 1, 1, Kind::field, at, Tile::air, {4, 1}});
  until(sim, [&] { return !sim.finished().empty(); });
  int full = 0;
  for (auto x = at.x; x < at.x + 4; ++x) {
    CHECK(sim.land().front(x, at.y + 1) == Tile::earth);
    bool all = true;
    for (auto down = 1; down <= 5; ++down) all &= core::blocked(sim.land(), {x, at.y + down});
    full += all ? 1 : 0;
  }
  CHECK(full >= 3); // as they cross the first column on their way there, by a tile over the hole
}

TEST_CASE("fields go between towers, up to the step outside their doors, and take none of their ground") {
  int between = 0;
  for (std::uint64_t seed = 1; seed <= 3; ++seed) {
    CAPTURE(seed);
    auto sim = crowd(seed, 12, 8);
    until(sim, [&] { return partsOf(sim, core::Job::Kind::hall).size() >= 5; });
    for (std::uint32_t i = 9; i <= 12; ++i) setRole(sim, i, Role::farmer);
    sim.order({sim.now() + 1, 9, Kind::give, {}, Tile::grain});
    until(sim, [&] { return partsOf(sim, core::Job::Kind::field).size() >= 4; });
    const auto halls = partsOf(sim, core::Job::Kind::hall);
    for (const auto& field : partsOf(sim, core::Job::Kind::field)) {
      bool left = false, right = false;
      for (const auto& hall : halls) {
        // A wall, and then a step
        CHECK((field.corner.x > hall.corner.x + hall.size.wide + 1 ||
               field.corner.x + field.size.wide < hall.corner.x - 1));
        left |= hall.corner.x < field.corner.x && hall.corner.x > field.corner.x - 24;
        right |= hall.corner.x > field.corner.x && hall.corner.x < field.corner.x + 24;
      }
      between += left && right ? 1 : 0;
    }
  }
  CHECK(between >= 3);
}

TEST_CASE("towers stop at 5 to 12 floors, which differs from one to the next") {
  std::set<std::size_t> heights;
  for (std::uint64_t seed = 1; seed <= 3; ++seed) {
    CAPTURE(seed);
    auto sim = crowd(seed, 40, 40);
    run(sim, 48000);
    std::map<std::int32_t, std::size_t> floors;
    for (const auto& part : partsOf(sim, core::Job::Kind::hall)) ++floors[part.corner.x];
    for (const auto& part : partsOf(sim, core::Job::Kind::home)) ++floors[part.corner.x];
    for (const auto& [left, count] : floors) {
      CHECK(count <= 12);
      heights.insert(count);
    }
  }
  CHECK(*heights.rbegin() >= 7);
}

TEST_CASE("farmers far from the chest farm where they are, beside the field there is") {
  Sim sim(1);
  constexpr std::int32_t far = 600;
  for (std::uint32_t i = 2; i <= 4; ++i) {
    const auto x = far + static_cast<std::int32_t>(i);
    REQUIRE(sim.order({sim.now() + 1, 0, Kind::join, {x, core::surface(1, x) - 1}}));
    sim.tick();
    sim.order({sim.now() + 1, i, Kind::give, {}, Tile::grain});
    setRole(sim, i, Role::farmer);
  }
  until(sim, [&] { return partsOf(sim, core::Job::Kind::field).size() >= 3; });
  const auto fields = partsOf(sim, core::Job::Kind::field);
  for (const auto& field : fields) {
    CHECK(std::abs(field.corner.x - far) < core::lookAround);
    CHECK(std::ranges::any_of(fields, [&](const core::Job& each) {
      return !each.isSame(field) && std::abs(each.corner.x - field.corner.x) <= 24;
    }));
  }
}

TEST_CASE("farmers with no seed don't leave bare fields behind them") {
  auto sim = crowd(1, 30, 0);
  for (std::uint32_t i = 1; i <= 30; ++i) setRole(sim, i, Role::farmer);
  run(sim, 2400);
  std::size_t bare = 0;
  for (const auto& each : sim.goals()) bare += each.goal.isField() && !each.done() ? 1 : 0;
  CHECK(!partsOf(sim, core::Job::Kind::field).empty());
  CHECK(bare <= 4);
}

TEST_CASE(
    "nobody but a farmer sees to a field, and one who's a farmer builds nothing, and gathers only earth") {
  auto sim = crowd(1, 6, 2);
  setRole(sim, 3, Role::farmer);
  setRole(sim, 4, Role::miner);
  for (int i = 0; i < 24000; ++i) {
    sim.tick();
    for (std::uint32_t each = 1; each <= 6; ++each) {
      for (const auto& job : sim.person(each)->jobs) {
        // But for earth, to fill what's low in a field
        const bool fills = job.finds() && job.part == core::Job::Part::step && job.material == Tile::earth;
        if (each == 3 && (job.isGoal() || job.finds())) REQUIRE((job.isField() || fills));
        if (each != 3) REQUIRE_FALSE(job.isField());
      }
    }
  }
  CHECK(partsOf(sim, core::Job::Kind::field).size() >= 1);
}

TEST_CASE("a ripe field comes before one that's still to be planted, however near that is") {
  auto sim = crowd(1, 1, 0);
  const Point far{40, core::surface(1, 40) - 1};
  sim.order({sim.now() + 1, 1, Kind::give, {}, Tile::grain});
  sim.order({sim.now() + 1, 1, Kind::field, far, Tile::air, {4, 1}});
  until(sim, [&] { return sim.goals().size() == 1 && sim.goals().front().broken; });
  const Point near{8, core::surface(1, 8) - 1};
  sim.order({sim.now() + 1, 1, Kind::field, near, Tile::air, {4, 1}});
  sim.tick();
  sim.order({sim.now() + 1, 1, Kind::stop, {}});
  setRole(sim, 1, Role::farmer);
  sim.tick();
  until(sim, [&] { return builds(sim, 1); });
  const auto& jobs = sim.person(1)->jobs;
  CHECK(std::ranges::find_if(jobs, &core::Job::isGoal)->corner.x == far.x);
}

TEST_CASE("a crowd too big for its woods goes hungry with no farmers, and with a few it doesn't") {
  const auto hungry = [](std::uint32_t count) {
    std::uint32_t found = 0;
    for (const std::uint64_t seed : {3U, 4U}) {
      auto sim = farmers(seed, 60, count);
      run(sim, 30000);
      for (int i = 0; i < 100; ++i) {
        run(sim, 200);
        for (std::uint32_t each = 1; each <= 60; ++each) {
          const auto& levels = sim.person(each)->levels;
          if (!sim.person(each)->alive() ||
              levels.of(core::Need::hunger, sim.now()) >= kind(core::Need::hunger).presses)
            ++found;
        }
      }
    }
    return found;
  };
  CHECK(hungry(4) * 2 < hungry(0));
}

TEST_CASE("farmers carry on from a save at any tick") {
  auto sim = farmers(2, 12, 4);
  for (int i = 0; i < 100; ++i) {
    auto again = Sim::load(sim.save());
    REQUIRE(again.has_value());
    if (!again) return;
    run(*again, 211);
    run(sim, 211);
    REQUIRE(again->hash() == sim.hash());
  }
}

TEST_CASE("nobody digs out what the chest stands on, on their way, by order or to clear a room") {
  auto sim = crowd(3, 1, 0);
  const auto [x, y] = sim.chestAt();
  sim.order({sim.now() + 1, 1, Kind::dig, {x, y + 1}});
  sim.order({sim.now() + 1, 1, Kind::clear, {x - 1, y + 1}, Tile::air, {3, 2}});
  run(sim, 6000);
  CHECK(core::kind(sim.land().front(x, y + 1)).solid);
  CHECK(sim.preview({sim.now() + 1, 1, Kind::dig, {x, y + 1}}).why == core::Refusal::chest);
  CHECK_FALSE(core::kind(sim.land().front(x - 1, y + 1)).solid);
  CHECK_FALSE(core::kind(sim.land().front(x, y + 2)).solid);
  auto crowded = farmers(3, 60, 4); // where it was gone within 10 minutes
  for (int i = 0; i < 24000; ++i) {
    crowded.tick();
    REQUIRE(core::stands(crowded.land(), crowded.chestAt()));
  }
}

namespace {

/** The columns near the chest with a tree, or a young one */
std::vector<std::int32_t> treesNear(Sim& sim) {
  std::vector<std::int32_t> found;
  const auto middle = sim.chestAt().x;
  for (auto x = middle - core::farthestTree; x <= middle + core::farthestTree; ++x) {
    if (sim.treeIn(x)) found.push_back(x);
  }
  for (const auto& [tick, plant] : sim.growing()) {
    const auto [x, y] = plant.at;
    if (std::ranges::contains(found, x)) continue; // it's in a hollow under a tree
    if (std::abs(x - middle) <= core::farthestTree && sim.land().front(x, y) == Tile::sapling)
      found.push_back(x);
  }
  std::ranges::sort(found);
  return found;
}

}

TEST_CASE("farmers plant trees where they've been cut, and not in a grove") {
  const auto after = [](std::uint64_t seed, std::uint32_t count) {
    auto sim = crowd(seed, 30, 10);
    for (std::uint32_t i = 0; i < count; ++i) setRole(sim, 11 + i, Role::farmer);
    run(sim, 36000);
    for (std::uint32_t i = 1; i <= 10; ++i) setRole(sim, i, Role::none); // who'd cut them as fast
    run(sim, 36000);
    const auto trees = treesNear(sim);
    for (std::size_t i = 1; i < trees.size(); ++i) CHECK(trees[i] - trees[i - 1] >= core::treesApart);
    return trees.size();
  };
  std::size_t with = 0, without = 0; // over several, as in any one they may come to the same
  for (std::uint64_t seed = 1; seed <= 6; ++seed) {
    with += after(seed, 1);
    without += after(seed, 0);
  }
  CHECK(with > 2 * without);
}

TEST_CASE("a farmer sees to whichever the chest has less of, food or wood") {
  for (const bool wood : {false, true}) {
    CAPTURE(wood);
    auto sim = crowd(1, 2, 0);
    std::vector<Tile> brought{Tile::fruit, Tile::grain};
    if (wood) brought.insert(brought.end(), 5, Tile::trunk);
    for (const auto what : brought) sim.order({sim.now() + 1, 2, Kind::give, {}, what});
    sim.order({sim.now() + 1, 2, Kind::unload, {}});
    until(sim, [&] { return sim.chest().count(brought.back()) > 0; });
    setRole(sim, 1, Role::farmer);
    const auto plants = [&] { return std::ranges::any_of(sim.person(1)->jobs, &core::Job::plantsTree); };
    const auto farms = [&] { return !partsOf(sim, core::Job::Kind::field).empty(); };
    until(sim, [&] { return plants() || farms(); });
    CHECK(farms() == wood);
    CHECK(plants() != wood);
  }
}
