#include <doctest/doctest.h>

#include "bench.hpp"
#include "crops.hpp"
#include "generate.hpp"
#include "replay.hpp"
#include "sim.hpp"
#include "trees.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <deque>
#include <fstream>
#include <limits>
#include <optional>
#include <ranges>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using core::Order;
using core::Point;
using core::Sim;
using core::Tile;
using Kind = core::Order::Kind;

namespace {

const core::Person& miner(const Sim& sim) { return *sim.person(1); }

bool idle(const Sim& sim) {
  return miner(sim).jobs.empty() && miner(sim).doing == core::Person::Doing::nothing;
}

/** Until there's nothing left to do, or far too long has gone by */
void settle(Sim& sim) {
  sim.tick();
  for (int i = 0; i < 10000 && !idle(sim); ++i) sim.tick();
  REQUIRE(idle(sim));
}

/** Until they've nothing to do, for as long as many trips take */
void finishAll(Sim& sim) {
  sim.tick();
  for (int i = 0; i < 100000 && !idle(sim); ++i) sim.tick();
  REQUIRE(idle(sim));
}

void run(Sim& sim, int ticks) {
  for (int i = 0; i < ticks; ++i) sim.tick();
}

/** Until nobody is asleep or eating, or on the way there or back */
void waken(Sim& sim) {
  const auto resting = [&] {
    for (std::uint32_t number = 1; sim.person(number) != nullptr; ++number) {
      const auto& jobs = sim.person(number)->jobs;
      if (!jobs.empty() && (core::needFor(jobs.front().kind) || jobs.front().part == core::Job::Part::back))
        return true;
    }
    return false;
  };
  for (int i = 0; i < 5000 && resting(); ++i) sim.tick();
}

std::uint32_t carries(const Sim& sim) { return miner(sim).carried.total(); }

Point ground(std::uint64_t seed, std::int32_t x) { return {x, core::surface(seed, x)}; }
Point above(Point at) { return {at.x, at.y - 1}; }

}

TEST_CASE("replays come out as recorded") {
  std::ifstream file(REPLAYS);
  int replays = 0;
  for (std::string line; std::getline(file, line); ++replays) {
    CAPTURE(line);
    std::istringstream stream(line);
    std::vector<std::string> words;
    for (std::string word; stream >> word;) words.push_back(word);
    REQUIRE(!words.empty());
    std::uint64_t expected = 0;
    const auto& last = words.back();
    REQUIRE(std::from_chars(last.data(), last.data() + last.size(), expected, 16).ec == std::errc{});
    const std::vector<std::string_view> asked(words.begin(), words.end() - 1);
    const auto hash = replay::play(asked);
    REQUIRE(hash.has_value());
    CHECK(hash == expected);
    CHECK(replay::play(asked, 37) == expected);
  }
  CHECK(replays > 0);
}

TEST_CASE("the lab reads every kind of order, and what it's given wrong is refused") {
  for (const auto& kind : core::orderKinds) {
    const auto text = "7:2:" + std::string(kind.name) + ":-3:4" + (kind.size ? ":8:3" : "");
    CHECK(replay::readOrder(text).has_value() == !(kind.material || kind.role));
    const auto order = replay::readOrder(text + (kind.role ? ":builder" : ":coal")).value_or(Order{});
    CHECK(order.tick == 7);
    CHECK(order.person == 2);
    CHECK(order.kind == kind.kind);
    CHECK(order.at == Point{-3, 4});
    CHECK(order.material == (kind.role ? Tile::air : Tile::coal));
    CHECK(order.role == (kind.role ? core::Role::builder : core::Role::none));
    CHECK(order.size == (kind.size ? core::Size{8, 3} : core::Size{}));
  }
  for (const auto* wrong : {"", "1:1:walk:0", "1:1:fly:0:0", "1:1:walk:0:0:", "1:1:walk:0:0:cheese",
                            "1:1:walk:0:0:air", "1:1:walk:0:0:coal:1", "x:1:walk:0:0", "1:1:role:0:0",
                            "1:1:role:0:0:coal", "1:1:clear:0:0", "1:1:clear:0:0:8", "1:1:clear:0:0:8:x"})
    CHECK_FALSE(replay::readOrder(wrong));
}

TEST_CASE("the lab takes orders from a file where there's a -") {
  std::istringstream file("1:1:dig:1:24\n\n2:1:stop:0:0\r\n3:1:walk:0:0");
  const std::array args{"run", "1", "200", "-", "4:1:stop:0:0"};
  CHECK(replay::gather(args, file) == std::vector<std::string>{"run", "1", "200", "1:1:dig:1:24",
                                                               "2:1:stop:0:0", "3:1:walk:0:0",
                                                               "4:1:stop:0:0"});
}

TEST_CASE("land is the same whatever order it's made in") {
  core::World forwards(9), backwards(9);
  for (auto x = 7; x >= -8; --x) {
    for (auto y = 7; y >= -3; --y) backwards.chunk({x, y});
  }
  CHECK(forwards.landHash({-8, -3}, 16, 11) == backwards.landHash({-8, -3}, 16, 11));
}

TEST_CASE("with no orders they stay where they are") {
  Sim sim(1);
  const auto start = miner(sim).at;
  CHECK(start == above(ground(1, 0)));
  run(sim, 200);
  CHECK(miner(sim).at == start);
  CHECK(sim.now() == 200);
}

TEST_CASE("they walk where they're told, over hills, in about the time it should take") {
  Sim sim(1);
  const auto target = above(ground(1, 60));
  REQUIRE(sim.order({1, 1, Kind::walk, target}));
  settle(sim);
  CHECK(miner(sim).at == target);
  CHECK(sim.now() > 3 * 60);
  CHECK(sim.now() < 4 * 60); // each step down has a tick of falling as well
}

TEST_CASE("they walk to what they're told to dig, dig it, and are named as who did") {
  Sim sim(1);
  const auto target = ground(1, 20);
  sim.order({1, 1, Kind::dig, target});
  settle(sim);
  CHECK(sim.land().front(target.x, target.y) == Tile::air);
  CHECK(sim.land().changedBy(target.x, target.y) == 1);
  CHECK(miner(sim).at.x == 19); // as soon as it's in reach
}

TEST_CASE("told to walk to a tile in mid-air, they pass through it once and carry on") {
  Sim sim(1);
  const Point beside{0, 22}; // a step up from where they start, over the ground
  REQUIRE(miner(sim).at.x == beside.x);
  REQUIRE(sim.land().front(beside.x, beside.y) == Tile::air);
  REQUIRE_FALSE(core::stands(sim.land(), beside));
  const auto next = above(ground(1, 10));
  sim.order({1, 1, Kind::walk, beside});
  settle(sim);
  CHECK(core::stands(sim.land(), miner(sim).at));
  sim.order({sim.now() + 1, 1, Kind::walk, beside});
  sim.order({sim.now() + 1, 1, Kind::walk, next});
  settle(sim);
  CHECK(miner(sim).at == next);
}

TEST_CASE("digging takes the time that the tile does") {
  Sim sim(1);
  const auto under = ground(1, 1); // as the chest stands on the one under them
  sim.order({1, 1, Kind::dig, under});
  run(sim, 6);
  CHECK(sim.land().front(under.x, under.y) == Tile::earth);
  run(sim, 1);
  CHECK(sim.land().front(under.x, under.y) == Tile::air);
}

TEST_CASE("they fall into a hole dug under them, and fill it again to get back up") {
  Sim sim(1);
  const auto start = above(ground(1, 6)); // away from the chest
  sim.order({1, 1, Kind::walk, start});
  for (auto deep = 0; deep < 4; ++deep) sim.order({1, 1, Kind::dig, {start.x, start.y + 1 + deep}});
  settle(sim);
  CHECK(miner(sim).at.y >= start.y + 4);
  sim.order({sim.now() + 1, 1, Kind::walk, start});
  settle(sim);
  CHECK(miner(sim).at == start);
}

TEST_CASE("jobs are done in the order they came, and stop drops them all") {
  Sim sim(1), stopped(1);
  const auto near = ground(1, 1), far = ground(1, 12);
  for (auto* each : {&sim, &stopped}) {
    each->order({1, 1, Kind::dig, far});
    each->order({1, 1, Kind::dig, near});
  }
  stopped.order({5, 1, Kind::stop, {}});
  settle(sim);
  CHECK(miner(sim).at.x < 5); // it came back for the second
  settle(stopped);
  CHECK(stopped.now() < 10);
  CHECK(stopped.land().front(near.x, near.y) != Tile::air);
}

TEST_CASE("stopping in the middle of a dig leaves the tile whole") {
  Sim sim(1);
  const auto under = ground(1, 1); // as the chest stands on the one under them
  sim.order({1, 1, Kind::dig, under});
  sim.order({4, 1, Kind::stop, {}});
  run(sim, 50);
  CHECK(sim.land().front(under.x, under.y) == Tile::earth);
  CHECK(sim.land().changedBy(under.x, under.y) == 0);
}

TEST_CASE("a way that's cut off is looked for again") {
  Sim sim(1);
  const auto target = above(ground(1, 30));
  sim.order({1, 1, Kind::walk, target});
  run(sim, 10);
  const auto gap = ground(1, 15);
  sim.land().set(gap.x, gap.y, Tile::air, 2);
  settle(sim);
  CHECK(miner(sim).at == target);
}

TEST_CASE("an order for a tick that has been is refused, and changes nothing") {
  Sim sim(1);
  run(sim, 10);
  const auto before = sim.hash();
  CHECK_FALSE(sim.order({10, 1, Kind::walk, {5, 0}}));
  CHECK(sim.hash() == before);
  CHECK_FALSE(sim.order({11, 1, static_cast<Kind>(core::orderKinds.size()), {5, 0}}));
  CHECK(sim.order({11, 1, Kind::walk, {5, 0}}));
  CHECK(sim.hash() != before);
}

TEST_CASE("orders that can't be done are given up on, and the next one is still done") {
  using Limits = std::numeric_limits<std::int32_t>;
  Sim sim(1);
  const auto start = miner(sim).at;
  sim.order({1, 99, Kind::walk, {5, 0}});
  sim.order({1, 0, Kind::stop, {}});
  sim.order({1, 1, Kind::walk, {0, start.y + 200}});
  sim.order({1, 1, Kind::walk, {Limits::min(), Limits::max()}});
  sim.order({1, 1, Kind::dig, {Limits::max(), Limits::min()}});
  sim.order({1, 1, Kind::dig, {0, start.y - 20}}); // the sky
  const auto target = above(ground(1, 3));
  sim.order({1, 1, Kind::walk, target});
  settle(sim);
  CHECK(miner(sim).at == target);
}

TEST_CASE("when an order was given makes no difference, only the tick it names") {
  Sim early(4), late(4);
  const Order order{100, 1, Kind::dig, ground(4, -25)};
  early.order(order);
  run(early, 60);
  run(late, 60);
  CHECK(early.hash() != late.hash()); // one is waiting
  late.order(order);
  CHECK(early.hash() == late.hash());
  run(early, 300);
  run(late, 300);
  CHECK(early.hash() == late.hash());
}

TEST_CASE("someone who joins gets the next number, and orders of their own") {
  Sim sim(1);
  const auto start = above(ground(1, 40));
  sim.order({1, 0, Kind::join, ground(1, 30)}); // in solid ground, so it's nobody
  sim.order({1, 0, Kind::join, {std::numeric_limits<std::int32_t>::max(), 0}});
  sim.order({1, 0, Kind::join, start});
  sim.order({1, 2, Kind::dig, ground(1, 41)});
  const auto first = miner(sim).at;
  run(sim, 30);
  REQUIRE(sim.person(2) != nullptr);
  CHECK(sim.person(3) == nullptr);
  CHECK(miner(sim).at == first);
  CHECK(sim.land().changedBy(41, ground(1, 41).y) == 2);
}

TEST_CASE("scattered miners start on their feet, inside the area, and in the same places each time") {
  Sim sim(5), again(5), refused(5);
  REQUIRE(replay::scatter(sim, "scatter:200:2000:300"));
  REQUIRE(replay::scatter(again, "scatter:200:2000:300"));
  for (const auto* wrong :
       {"scatter:200:2000", "scatter:0:2000:300", "scatter:200:0:300", "scatter:200:2000:5000"})
    CHECK_FALSE(replay::scatter(refused, wrong));
  sim.tick();
  again.tick();
  CHECK(sim.hash() == again.hash());
  CHECK(sim.person(202) == nullptr);
  int deep = 0;
  for (std::uint32_t number = 2; number <= 201; ++number) {
    REQUIRE(sim.person(number) != nullptr);
    const auto at = sim.person(number)->at;
    CHECK(core::stands(sim.land(), at));
    CHECK_FALSE(core::kind(sim.land().front(at.x, at.y)).solid);
    CHECK(at.x >= -1000);
    CHECK(at.x < 1000);
    const auto depth = at.y - core::surface(5, at.x);
    CHECK(depth >= -1);
    CHECK(depth < 299);
    if (depth > 20) ++deep;
  }
  CHECK(deep > 100);
}

TEST_CASE("timing a run keeps everyone busy, and comes out the same each time") {
  const std::vector<std::string_view> asked{"bench", "1", "2500", "scatter:20:300:60", "1:0:join:0:0"};
  const auto result = bench::time(asked).value_or(bench::Result{});
  CHECK(result.miners == 22);
  CHECK(result.milliseconds.size() == 2500);
  CHECK(result.busy > 0.8);
  CHECK(result.hauled > 0);
  CHECK(bench::time(asked).value_or(bench::Result{}).hash == result.hash);
  auto collapsing = asked;
  collapsing.emplace_back("collapse:100");
  const auto collapsed = bench::time(collapsing).value_or(bench::Result{});
  CHECK(collapsed.collapsed == 100);
  CHECK(collapsed.hash != result.hash);
  for (const auto* wrong : {"collapse:2500", "collapse:1", "collapse:"})
    CHECK_FALSE(bench::time(std::vector<std::string_view>{"bench", "1", "2500", wrong}).has_value());
  CHECK_FALSE(bench::time(std::vector<std::string_view>{"bench", "1", "1"}).has_value());
}

TEST_CASE("looking around while it runs changes nothing") {
  Sim watched(2), alone(2);
  for (auto* sim : {&watched, &alone}) sim->order({5, 1, Kind::dig, ground(2, 40)});
  for (int i = 0; i < 300; ++i) {
    watched.land().chunk({i % 40 - 20, i % 7});
    if (i % 50 == 0) watched.land().forget();
    watched.tick();
    alone.tick();
  }
  CHECK(watched.hash() == alone.hash());
}

TEST_CASE("land that nobody is near any more is thrown away, but for what they changed") {
  Sim sim(2);
  for (std::int32_t x = 0; x < 100; ++x) sim.land().chunk({x, 0});
  for (int i = 0; i < 3 * 60 * core::ticksPerSecond; ++i) sim.tick();
  CHECK(sim.land().held() < 10);
}

TEST_CASE("each chunk lists who is in it, however they got there") {
  Sim sim(3);
  REQUIRE(replay::scatter(sim, "scatter:60:300:80"));
  for (std::uint32_t number = 1; number <= 61; ++number) {
    const auto x = static_cast<std::int32_t>(number * 37 % 300) - 150;
    sim.order({2, number, Kind::walk, above(ground(3, x))});
  }
  const auto check = [](const Sim& checked) {
    std::size_t people = 0;
    for (std::int32_t y = -8; y < 16; ++y) {
      for (std::int32_t x = -12; x < 12; ++x) {
        const core::Place place{x, y};
        const auto& here = checked.in(place);
        CHECK(std::ranges::is_sorted(here.people));
        people += here.people.size();
        for (const auto number : here.people) {
          const auto at = checked.person(number)->at;
          CHECK(core::World::placeOf(at.x, at.y) == place);
        }
      }
    }
    CHECK(people == 61);
  };
  sim.tick();
  const auto from = core::World::placeOf(miner(sim).at.x, miner(sim).at.y);
  for (int i = 0; i < 40; ++i) {
    run(sim, 10);
    check(sim);
    const auto loaded = Sim::load(sim.save());
    REQUIRE(loaded.has_value());
    if (loaded) check(*loaded);
  }
  CHECK_FALSE(std::ranges::contains(sim.in(from).people, 1U)); // so someone did cross
}

namespace {

/** Told to dig at the surface, a gentle slope away on one side and then the other */
void climbOut(Sim& sim, std::uint64_t seed) {
  for (std::int32_t turn = 0; turn < 12; ++turn) {
    const auto at = miner(sim).at;
    const auto deep = at.y - core::surface(seed, at.x);
    if (deep <= 2) return;
    const auto along = (turn % 2 == 0 ? 1 : -1) * (20 + (2 + turn / 4) * deep);
    sim.order({sim.now() + 1, 1, Kind::dig, ground(seed, at.x + along)});
    settle(sim);
  }
}

}

TEST_CASE("what's buried nearly always gets dug, and they can always dig their way up again") {
  int buried = 0, dug = 0, out = 0;
  for (std::uint64_t seed = 1; seed <= 12; ++seed) {
    for (const auto& [across, deep] : {Point{0, 25}, Point{30, 12}, Point{-20, 45}, Point{6, 60}}) {
      Sim sim(seed);
      const Point target{across, miner(sim).at.y + deep};
      if (core::kind(sim.land().front(target.x, target.y)).digging == 0) continue; // a cave
      ++buried;
      sim.order({1, 1, Kind::dig, target});
      settle(sim); // which they always do, even if it's by giving up
      if (sim.land().front(target.x, target.y) == Tile::air) ++dug;
      climbOut(sim, seed);
      if (miner(sim).at.y <= core::surface(seed, miner(sim).at.x) + 2) ++out;
    }
  }
  CHECK(buried > 24);
  CHECK(dug >= buried * 19 / 20);
  CHECK(out == buried);
}

TEST_CASE("a tunnel that's blocked or loses its floor while it's dug is finished another way") {
  for (const auto tile : {Tile::bedrock, Tile::air}) {
    Sim sim(1);
    const auto start = miner(sim).at;
    const Point target{12, start.y + 14};
    REQUIRE(core::kind(sim.land().front(target.x, target.y)).solid);
    sim.order({1, 1, Kind::dig, target});
    run(sim, 60);
    const auto at = miner(sim).at;
    REQUIRE(at != start);
    for (std::int32_t x = -1; x <= 3; ++x) sim.land().set(at.x + x, at.y + 3, tile, 2);
    settle(sim);
    CHECK(sim.land().front(target.x, target.y) == Tile::air);
  }
}

TEST_CASE("a crowd digging through each other's ways gets things done, and nobody keeps at it forever") {
  Sim sim(2);
  constexpr std::uint32_t crowd = 40;
  for (std::uint32_t i = 0; i < crowd; ++i)
    sim.order({1, 0, Kind::join, above(ground(2, static_cast<std::int32_t>(i) - 20))});
  std::vector<Point> targets;
  for (std::uint32_t i = 0; i < crowd; ++i) { // each under someone on the other side
    const auto x = 20 - static_cast<std::int32_t>(i);
    targets.push_back({x, ground(2, x).y + 6 + static_cast<std::int32_t>(i % 5) * 4});
    sim.order({2, i + 2, Kind::dig, targets.back()});
  }
  run(sim, 3000);
  std::size_t open = 0;
  for (const auto at : targets) open += core::kind(sim.land().front(at.x, at.y)).solid ? 0 : 1;
  CHECK(open >= crowd * 4 / 5);
  for (std::uint32_t number = 2; number < crowd + 2; ++number) {
    CHECK(sim.person(number)->jobs.empty());
  }
}

TEST_CASE(
    "each step goes on from the one before, by its kind, even in a crowd that builds under each other") {
  Sim sim(4);
  REQUIRE(replay::scatter(sim, "scatter:200:300:80"));
  for (std::uint32_t number = 1; number <= 201; number += 3)
    sim.order({2, number, Kind::give, {}, Tile::ladder});
  bench::Work work;
  std::array<int, 9> kinds{};
  for (int i = 0; i < 4000; ++i) {
    work.give(sim);
    sim.tick();
    int wrong = 0;
    for (std::uint32_t number = 1; number <= 201; ++number) {
      const auto& person = *sim.person(number);
      auto from = person.doing == core::Person::Doing::moving ? person.to : person.at;
      for (const auto& step : std::views::reverse(person.path)) {
        if (!core::follows(from, step)) ++wrong;
        from = step.at;
        ++kinds.at(static_cast<std::size_t>(step.how));
      }
    }
    REQUIRE(wrong == 0);
    if (i % 200 == 0) REQUIRE(Sim::load(sim.save()).has_value()); // which refuses any that don't
  }
  CHECK(std::ranges::min(kinds) > 0);
}

TEST_CASE("what's shut in by bedrock is given up on") {
  Sim sim(1);
  const auto start = miner(sim).at;
  const Point target{10, start.y + 10};
  for (std::int32_t y = -1; y <= 1; ++y) {
    for (std::int32_t x = -1; x <= 1; ++x) {
      sim.land().set(target.x + x, target.y + y, x == 0 && y == 0 ? Tile::coal : Tile::bedrock, 2);
    }
  }
  sim.order({1, 1, Kind::dig, target});
  settle(sim);
  CHECK(sim.land().front(target.x, target.y) == Tile::coal);
}

namespace {

/** Has them dig up earth put beside them, until they have enough to build with */
void gather(Sim& sim, int count) {
  const Point beside{miner(sim).at.x + 1, miner(sim).at.y};
  for (int i = 0; i < count; ++i) {
    sim.land().set(beside.x, beside.y, Tile::earth, 1);
    sim.order({sim.now() + 1, 1, Kind::dig, beside});
    settle(sim);
  }
  REQUIRE(carries(sim) == static_cast<std::uint32_t>(count));
}

/** Open from the ground down, with solid sides and floor, whatever caves there are */
void pit(Sim& sim, std::int32_t left, std::int32_t wide, std::int32_t top, std::int32_t deep) {
  for (auto y = top; y <= top + deep; ++y) {
    for (auto x = left - 1; x <= left + wide; ++x) {
      const bool open = x >= left && x < left + wide && y < top + deep;
      sim.land().set(x, y, open ? Tile::air : Tile::stone, 2);
    }
  }
}

}

TEST_CASE("they walk to a hole and fill it, with one of what they carry") {
  Sim sim(1);
  gather(sim, 3);
  const auto had = carries(sim);
  const auto hole = ground(1, 20);
  sim.land().set(hole.x, hole.y, Tile::air, 2);
  sim.order({sim.now() + 1, 1, Kind::place, hole, Tile::earth});
  settle(sim);
  CHECK(sim.land().front(hole.x, hole.y) == Tile::earth);
  CHECK(sim.land().changedBy(hole.x, hole.y) == 1);
  CHECK(carries(sim) == had - 1);
  CHECK(miner(sim).at.x == 19); // as soon as it's in reach
}

TEST_CASE("a hole deeper than they are is filled from inside, and they come up with it") {
  Sim sim(1);
  gather(sim, 4);
  const auto start = miner(sim).at;
  const auto top = start.y + 1;
  pit(sim, start.x, 1, top, 4);
  for (auto y = top + 3; y >= top; --y) sim.order({sim.now() + 1, 1, Kind::place, {start.x, y}, Tile::earth});
  settle(sim);
  for (auto y = top; y < top + 4; ++y) CHECK(sim.land().front(start.x, y) == Tile::earth);
  CHECK(miner(sim).at == start);
  CHECK(std::ranges::contains(sim.in(core::World::placeOf(start.x, start.y)).people, 1U));
}

TEST_CASE("a step they're told to build is a way out of a pit") {
  Sim sim(1);
  gather(sim, 3);
  constexpr std::int32_t left = 3; // where the ground is level
  const auto top = ground(1, left).y;
  for (std::int32_t x = left - 1; x <= left + 3; ++x) REQUIRE(ground(1, x).y == top);
  pit(sim, left, 3, top, 2);
  const Point out{left - 1, top - 1}, middle{left + 1, top + 1};
  sim.order({sim.now() + 1, 1, Kind::walk, middle});
  sim.order({sim.now() + 1, 1, Kind::place, {left, top + 1}, Tile::earth});
  settle(sim);
  REQUIRE(miner(sim).at == middle);
  const auto had = carries(sim);
  sim.order({sim.now() + 1, 1, Kind::walk, out});
  settle(sim);
  CHECK(miner(sim).at == out);
  CHECK(carries(sim) == had); // with nothing more dug or built
}

namespace {

constexpr std::int32_t pitLeft = 3; // where the ground is level

/** Makes a pit, and sends them to the bottom. Returns where the chest is, a little way from the top of it. */
Point intoPit(Sim& sim, std::int32_t wide, std::int32_t deep) {
  const auto top = ground(1, pitLeft).y;
  pit(sim, pitLeft, wide, top, deep);
  sim.order({sim.now() + 1, 1, Kind::walk, {pitLeft + wide / 2, top + deep - 1}});
  settle(sim);
  REQUIRE(miner(sim).at.y == top + deep - 1);
  return sim.chestAt();
}

/** Changes what the sides and the floor of a pit are made of, all the way around and too thick to dig past */
void line(Sim& sim, std::int32_t wide, std::int32_t deep, Tile tile) {
  const auto top = ground(1, pitLeft).y;
  for (auto y = top; y <= top + deep; ++y) {
    sim.land().set(pitLeft - 1, y, tile, 2);
    sim.land().set(pitLeft + wide, y, tile, 2);
  }
  for (auto x = pitLeft; x < pitLeft + wide; ++x) sim.land().set(x, top + deep, tile, 2);
}

}

TEST_CASE("from the bottom of a pit they get back to a chest at the top by themselves") {
  for (const auto tiles : {0, 3, 30}) {
    for (const auto wide : {1, 3, 9, 30}) {
      for (const auto deep : {2, 5, 20, 45}) {
        CAPTURE(tiles);
        CAPTURE(wide);
        CAPTURE(deep);
        Sim sim(1);
        if (tiles > 0) gather(sim, tiles);
        const auto chest = intoPit(sim, wide, deep);
        const auto down = sim.now();
        // Someone with nothing has no reason to unload
        sim.order({sim.now() + 1, 1, tiles > 0 ? Kind::unload : Kind::walk, chest});
        settle(sim);
        CHECK(core::reaches(sim.land(), miner(sim).at, chest));
        CHECK((carries(sim) == 0 || tiles == 0));
        CHECK(sim.now() < down + 100 * static_cast<std::uint64_t>(deep));
      }
    }
  }
}

TEST_CASE("between walls they can't dig, they get out with tiles, or climb with none, which is slow") {
  constexpr std::int32_t deep = 6;
  for (const auto tiles : {0, 3, 12}) {
    CAPTURE(tiles);
    Sim sim(1);
    if (tiles > 0) gather(sim, tiles);
    const auto chest = intoPit(sim, 2, deep);
    line(sim, 2, deep, Tile::bedrock);
    const auto from = sim.now();
    sim.order({sim.now() + 1, 1, Kind::walk, chest});
    settle(sim);
    CHECK(miner(sim).at == chest);
    if (tiles == 0) CHECK(sim.now() - from >= (deep - 1) * core::scaling);
  }
}

TEST_CASE("nobody stops halfway up a wall, though they get tired or are told something else to do next") {
  constexpr std::int32_t deep = 20;
  Sim sim(1);
  const auto chest = intoPit(sim, 1, deep);
  line(sim, 1, deep, Tile::bedrock);
  sim.order({sim.now() + 1, 1, Kind::walk, chest});
  auto highest = miner(sim).at.y;
  for (int i = 0; i < 2000 && miner(sim).at != chest; ++i) {
    if (i == 100) sim.order({sim.now() + 1, 1, Kind::unload, {}});
    sim.tick();
    CHECK(miner(sim).at.y <= highest + 1); // but for the ground on the way to the chest
    highest = std::min(highest, miner(sim).at.y);
    auto again = Sim::load(sim.save());
    REQUIRE(again.has_value());
    if (again) CHECK(again->hash() == sim.hash());
  }
  CHECK(miner(sim).at == chest);
}

TEST_CASE("everyone gets out of a pit, though they start on the same tile") {
  for (const auto wide : {1, 4}) {
    CAPTURE(wide);
    constexpr std::uint32_t crowd = 12;
    Sim sim(1);
    const auto top = ground(1, pitLeft).y;
    pit(sim, pitLeft, wide, top, 15);
    const Point out{pitLeft - 1, top - 1};
    for (std::uint32_t i = 0; i < crowd; ++i) sim.order({1, 0, Kind::join, {pitLeft, top + 14}});
    for (std::uint32_t i = 0; i < crowd; ++i) sim.order({2, i + 2, Kind::walk, out});
    run(sim, 4000);
    for (std::uint32_t number = 2; number < crowd + 2; ++number) {
      CAPTURE(number);
      CHECK(sim.person(number)->jobs.empty());
      CHECK(sim.person(number)->at == out);
    }
    CHECK(core::stands(sim.land(), out));
  }
}

TEST_CASE("after digging deep they get back to a chest on the ground, in any land") {
  int trips = 0, dug = 0, back = 0;
  for (std::uint64_t seed = 1; seed <= 12; ++seed) {
    for (const auto& [across, deep] : {Point{0, 25}, Point{30, 12}, Point{-20, 45}, Point{6, 60}}) {
      Sim sim(seed);
      const auto home = miner(sim).at;
      const Point target{across, home.y + deep};
      if (core::kind(sim.land().front(target.x, target.y)).digging == 0) continue; // a cave
      ++trips;
      sim.order({1, 1, Kind::dig, target});
      sim.order({1, 1, Kind::unload, home});
      finishAll(sim); // however long it takes to climb back with no ladders
      if (sim.land().front(target.x, target.y) == Tile::air) ++dug;
      // They may have dug a little since, on the way to something to eat
      if (carries(sim) < 10 && sim.chest().total() > 0) ++back;
    }
  }
  CHECK(trips > 24);
  CHECK(dug >= trips * 19 / 20); // and not filled in again on the way
  CHECK(back == trips);
}

TEST_CASE("a way says how each step is made: over a drop, down one, up a step and straight up") {
  using core::How;
  const auto kinds = [](const std::optional<std::vector<core::Step>>& way) {
    std::vector<How> found;
    for (const auto& step : way.value_or(std::vector<core::Step>{})) found.insert(found.begin(), step.how);
    return found;
  };
  constexpr std::int32_t y = -200; // in the sky, with only what's put there
  core::World world(1);
  const auto floor = [&world](std::int32_t x, std::int32_t down) {
    world.set(x, y + down + 1, Tile::bedrock, 1);
  };
  core::Search search;
  const auto open = [&](Point to) {
    return kinds(search.find(world, {0, y}, to, [to](Point at) { return at == to; }));
  };
  std::uint32_t ladders = 0;
  const auto made = [&](Point to) {
    return kinds(
        search.ahead(world, {0, y}, to, 12,
                     {.digging = [&](Point at) { return core::kind(world.front(at.x, at.y)).digging; },
                      .fills = [](Point) { return true; },
                      .tiles = 5,
                      .ladders = ladders,
                      .hangs = [](Point) { return true; },
                      .willDo = [to](Point at) { return at == to; }}));
  };
  floor(0, 0);
  floor(1, 0);
  floor(2, -1);
  floor(3, 1);
  CHECK(open({2, y - 1}) == std::vector{How::walk, How::up});
  CHECK(open({3, y + 1}) == std::vector{How::walk, How::up, How::drop, How::fall, How::fall});
  CHECK(made({2, y - 1}) == std::vector{How::walk, How::up});
  floor(-3, 0);
  CHECK(made({-3, y}) == std::vector{How::bridge, How::bridge, How::walk});
  for (std::int32_t up = 0; up < 4; ++up) { // walls that leave only one way
    for (const auto side : {-1, 1}) world.set(side, y - up, Tile::bedrock, 1);
    world.setBack(0, y - up, Tile::earth, 1); // or they'd count on taking back what they place, and climb
  }
  CHECK(made({0, y - 2}) == std::vector{How::rise, How::rise});
  ladders = 5;
  CHECK(made({0, y - 2}) == std::vector{How::ladder, How::ladder});
  world.set(0, y, Tile::ladder, 1);
  world.set(0, y - 1, Tile::ladder, 1);
  CHECK(made({0, y - 2}) == std::vector{How::climb, How::climb});
  CHECK(open({0, y - 2}) == std::vector{How::climb, How::climb});
}

TEST_CASE("nobody walks into solid ground, and an open way is taken without changing anything") {
  Sim sim(1);
  const auto start = miner(sim).at;
  sim.order({1, 1, Kind::walk, {5, start.y + 10}});
  REQUIRE(core::kind(sim.land().front(5, start.y + 10)).solid);
  settle(sim);
  CHECK(miner(sim).at == start);
  const auto before = sim.land().hash();
  sim.order({sim.now() + 1, 1, Kind::walk, above(ground(1, 60))});
  settle(sim);
  CHECK(miner(sim).at == above(ground(1, 60)));
  CHECK(sim.land().hash() == before);
}

TEST_CASE("what can't be placed is given up on, and costs nothing") {
  Sim sim(1);
  const auto start = miner(sim).at;
  const Point beside{start.x + 1, start.y};
  CHECK_FALSE(sim.order({1, 1, Kind::place, beside}));
  CHECK_FALSE(sim.order({1, 1, Kind::place, beside, static_cast<Tile>(core::kinds.size())}));
  gather(sim, 2);
  const auto had = carries(sim);
  const auto next = sim.now() + 1;
  sim.order({next, 1, Kind::walk, {start.x + 1, start.y}});
  sim.order({next, 1, Kind::place, sim.chestAt(), Tile::earth});
  sim.order({next, 1, Kind::walk, start});
  sim.order({next, 1, Kind::place, ground(1, 3), Tile::earth});             // solid already
  sim.order({next, 1, Kind::place, {start.x, start.y - 1}, Tile::earth});   // nothing to hold on to
  sim.order({next, 1, Kind::place, {start.x, start.y + 200}, Tile::earth}); // no way there, or solid
  sim.order({next, 1, Kind::place, {std::numeric_limits<std::int32_t>::max(), 0}, Tile::earth});
  sim.order({next, 1, Kind::place, beside, Tile::granite}); // which they don't have
  settle(sim);
  CHECK(carries(sim) == had);
  CHECK(sim.land().front(beside.x, beside.y) == Tile::air);
  CHECK(sim.land().front(sim.chestAt().x, sim.chestAt().y) == Tile::air);
}

TEST_CASE("nobody is built over: they wait a while for whoever is there to go") {
  for (const bool goes : {true, false}) {
    Sim sim(1);
    gather(sim, 1);
    const auto spot = above(ground(1, 1));
    const auto now = sim.now();
    sim.order({now + 1, 0, Kind::join, spot});
    sim.order({now + 1, 1, Kind::place, spot, Tile::earth});
    if (goes) sim.order({now + 20, 2, Kind::walk, above(ground(1, 8))});
    run(sim, 19);
    CHECK(sim.land().front(spot.x, spot.y) == Tile::air);
    settle(sim);
    CHECK(sim.land().front(spot.x, spot.y) == (goes ? Tile::earth : Tile::air));
    CHECK(sim.now() < now + 100);
  }
}

TEST_CASE("stopping partway through placing leaves it undone, and them with the tile") {
  Sim sim(1);
  gather(sim, 1);
  const auto had = carries(sim);
  const auto spot = above(ground(1, 1));
  sim.order({sim.now() + 1, 1, Kind::place, spot, Tile::earth});
  sim.order({sim.now() + 3, 1, Kind::stop, {}});
  run(sim, 2);
  CHECK(miner(sim).doing == core::Person::Doing::placing);
  run(sim, 10);
  CHECK(idle(sim));
  CHECK(sim.land().front(spot.x, spot.y) == Tile::air);
  CHECK(carries(sim) == had);
}

TEST_CASE("a tile placed underfoot takes everyone standing there up with it") {
  Sim sim(1);
  gather(sim, 1);
  const auto start = miner(sim).at;
  pit(sim, start.x, 1, start.y + 1, 2);
  const Point deep{start.x, start.y + 2};
  sim.order({sim.now() + 1, 0, Kind::join, deep});
  run(sim, 10);
  REQUIRE(miner(sim).at == deep);
  sim.order({sim.now() + 1, 2, Kind::dig, {deep.x + 1, deep.y}}); // which is stone, and slow
  sim.order({sim.now() + 1, 1, Kind::place, deep, Tile::earth});
  run(sim, 5);
  CHECK(sim.land().front(deep.x, deep.y) == Tile::earth);
  CHECK(miner(sim).at == above(deep));
  CHECK(sim.person(2)->at == above(deep));
  run(sim, 200);                                            // by hand
  CHECK(sim.land().front(deep.x + 1, deep.y) == Tile::air); // they went on with it from there
}

TEST_CASE("with a full bag they go to the chest, come back, and finish what they were told") {
  for (std::uint64_t seed = 1; seed <= 6; ++seed) {
    CAPTURE(seed);
    Sim sim(seed);
    const auto start = miner(sim).at;
    std::vector<Point> targets;
    for (std::int32_t y = 0; y < 5; ++y) { // several bags of it
      for (std::int32_t x = 5; x < 45; ++x)
        targets.push_back({start.x + x, core::surface(seed, start.x + x) + y});
    }
    for (const auto at : targets) sim.order({1, 1, Kind::dig, at});
    sim.tick();
    int trips = 0;
    bool going = false;
    for (int i = 0; i < 30000 && !idle(sim); ++i) {
      const auto& jobs = miner(sim).jobs;
      const bool goes = !jobs.empty() && jobs.front().part == core::Job::Part::need;
      if (goes && !going) {
        ++trips;
        CHECK(miner(sim).carried.emptySlots() == 0); // never with slots to spare
      }
      going = goes;
      sim.tick();
    }
    REQUIRE(idle(sim));
    CHECK(trips >= 1);
    CHECK(sim.chest().total() > 50);
    // Some are filled in again to get about, but none are left as they were
    for (const auto at : targets) CHECK(sim.land().changedBy(at.x, at.y) == 1);
  }
}

TEST_CASE(
    "a job can be put off for a need, and that for another, and giving up on one ends what it was for") {
  using core::Job;
  using Part = core::Job::Part;
  const Job work{.kind = Job::Kind::dig, .at = {9, 9}};
  const Job after{.kind = Job::Kind::walk, .at = {5, 5}};
  const Job fetch{.kind = Job::Kind::dig, .at = {1, 1}};
  const Job unload{.kind = Job::Kind::unload, .at = {0, 0}};
  const auto parts = [](const std::deque<Job>& jobs) {
    std::vector<Part> found(jobs.size());
    std::ranges::transform(jobs, found.begin(), &Job::part);
    return found;
  };
  std::deque<Job> jobs{work, after};
  core::putOff(jobs, fetch, {8, 8});
  CHECK(parts(jobs) == std::vector{Part::need, Part::back, Part::work, Part::work});
  CHECK(jobs[1].at == Point{8, 8});
  core::putOff(jobs, unload, {2, 2});
  CHECK(parts(jobs) == std::vector{Part::need, Part::back, Part::need, Part::back, Part::work, Part::work});
  CHECK(core::inOrder(jobs));

  auto given = jobs; // up on the inner one, so on the outer one and the work too
  core::giveUpNeed(given);
  REQUIRE(given.size() == 1);
  CHECK(given.front().at == after.at);

  jobs.pop_front(); // done with the inner one, and put off again on the way back from it
  CHECK(core::inOrder(jobs));
  core::putOff(jobs, unload, {3, 3});
  CHECK(jobs.size() == 6);
  CHECK(jobs[1].at == Point{3, 3});
  CHECK(jobs[2].at == fetch.at);
  CHECK(core::inOrder(jobs));

  CHECK(core::inOrder({}));
  Job need = unload, back = after;
  need.part = Part::need;
  back.part = Part::back;
  CHECK_FALSE(core::inOrder({need}));
  CHECK_FALSE(core::inOrder({need, work}));
  CHECK_FALSE(core::inOrder({need, back}));
  CHECK_FALSE(core::inOrder({back, back, work}));
}

TEST_CASE("something too deep for one bag is still reached") {
  for (std::uint64_t seed = 1; seed <= 4; ++seed) {
    CAPTURE(seed);
    Sim sim(seed);
    Point target{40, miner(sim).at.y + 250};
    while (!core::kind(sim.land().front(target.x, target.y)).solid) ++target.y;
    sim.order({1, 1, Kind::dig, target});
    sim.tick();
    // Long, as with no wood left they may dig all the way home by hand, hungry and tired
    for (int i = 0; i < 300000 && !idle(sim); ++i) {
      if (i % 10000 == 0) sim.order({sim.now() + 1, 1, Kind::give, {}, Tile::fruit}); // or they'd starve
      sim.tick();
    }
    CHECK(sim.land().front(target.x, target.y) == Tile::air);
    CHECK(sim.chest().total() > 0);
  }
}

TEST_CASE("with no way home from a full bag, they give up on what they were digging, and don't try forever") {
  Sim sim(1);
  pit(sim, pitLeft, 2, ground(1, pitLeft).y, 6);
  sim.order({1, 1, Kind::walk, {pitLeft, ground(1, pitLeft).y + 5}});
  settle(sim);
  const auto [x, y] = miner(sim).at;
  for (std::int32_t side = -1; side <= 2; ++side) {
    for (std::int32_t up = -2; up <= 1; ++up) {
      const bool open = side >= 0 && side <= 1 && up >= -1 && up <= 0;
      sim.land().set(x + side, y + up, open ? Tile::air : Tile::bedrock, 2);
    }
  }
  const auto beside = Point{x + 1, y};
  for (std::uint32_t i = 0; i < core::personSlots * core::mostInSlot; ++i) {
    sim.land().set(beside.x, beside.y, Tile::earth, 2);
    sim.order({sim.now() + 1, 1, Kind::dig, beside});
    settle(sim);
  }
  REQUIRE_FALSE(miner(sim).carried.hasRoom(Tile::earth));
  sim.land().set(beside.x, beside.y, Tile::earth, 2);
  sim.order({sim.now() + 1, 1, Kind::dig, beside});
  settle(sim); // so it ends
  CHECK(sim.chest().total() == 0);
}

TEST_CASE("a crowd left digging keeps hauling, and nobody is stopped for being full") {
  Sim sim(1);
  REQUIRE(replay::scatter(sim, "scatter:100:600:80"));
  bench::Work work;
  constexpr int ticks = 10000;
  std::vector<int> still(102);
  std::uint64_t before = 0;
  for (int i = 1; i <= ticks; ++i) {
    work.give(sim);
    sim.tick();
    for (std::uint32_t number = 1; number <= 101; ++number) {
      if (sim.person(number)->doing == core::Person::Doing::nothing) ++still[number];
    }
    if (i % 2500 == 0) {
      CHECK(sim.chest().total() > before + 900);
      before = sim.chest().total();
    }
  }
  CHECK(std::ranges::max(still) < ticks / 10);
}

namespace {

std::int32_t leftIn(Sim& sim, Point corner, core::Size size) {
  std::int32_t left = 0;
  for (auto y = corner.y; y < corner.y + size.tall; ++y) {
    for (auto x = corner.x; x < corner.x + size.wide; ++x)
      left += core::kind(sim.land().front(x, y)).digging > 0 ? 1 : 0;
  }
  return left;
}

/** How many holes there are in the floor of what was cleared */
std::int32_t holesUnder(Sim& sim, Point corner, core::Size size) {
  std::int32_t holes = 0;
  for (auto x = corner.x; x < corner.x + size.wide; ++x)
    holes += core::stands(sim.land(), {x, corner.y + size.tall - 1}) ? 0 : 1;
  return holes;
}

}

TEST_CASE("shafts, level tunnels and rooms are cleared, whatever land they're in") {
  std::int32_t trips = 0;
  for (std::uint64_t seed = 1; seed <= 12; ++seed) {
    for (const auto size : {core::Size{1, 20}, core::Size{30, 1}, core::Size{12, 5}, core::Size{20, 12}}) {
      for (const auto across : {-35, 4}) {
        CAPTURE(seed);
        CAPTURE(size.wide);
        CAPTURE(across);
        Sim sim(seed);
        const Point corner{across, miner(sim).at.y + 12};
        REQUIRE(leftIn(sim, corner, size) > 0);
        sim.order({1, 1, Kind::clear, corner, Tile::air, size});
        finishAll(sim);
        CHECK(leftIn(sim, corner, size) == 0);
        CHECK(holesUnder(sim, corner, size) == 0);
        if (sim.chest().total() > 0) ++trips;
      }
    }
  }
  CHECK(trips > 12); // so they also come back to a room, and don't fill it in on the way
}

TEST_CASE("a room is started from the side that's nearer, by the time they get to it") {
  Sim sim(1);
  const auto y = miner(sim).at.y + 5;
  sim.order({1, 1, Kind::clear, {-20, y}, Tile::air, {10, 2}});
  sim.order({1, 1, Kind::clear, {-40, y}, Tile::air, {10, 2}});
  sim.order({1, 1, Kind::clear, {5, y}, Tile::air, {10, 2}});
  sim.tick();
  const auto& jobs = miner(sim).jobs;
  REQUIRE(jobs.size() == 3);
  CHECK(jobs[0].at == Point{-11, y});
  CHECK(jobs[1].at == Point{-31, y});
  CHECK(jobs[2].at == Point{5, y});
}

TEST_CASE("what can't be dug in a room is left, and the rest is still cleared") {
  Sim sim(1);
  const Point corner{4, miner(sim).at.y + 10};
  constexpr core::Size size{10, 6};
  for (const auto at : {Point{0, 0}, Point{5, 0}, Point{4, 3}, Point{9, 5}})
    sim.land().set(corner.x + at.x, corner.y + at.y, Tile::bedrock, 2);
  sim.order({1, 1, Kind::clear, corner, Tile::air, size});
  finishAll(sim);
  CHECK(leftIn(sim, corner, size) == 0);
  CHECK(sim.land().front(corner.x + 5, corner.y) == Tile::bedrock);
}

TEST_CASE("several can clear the same room") {
  Sim sim(2);
  const Point corner{-10, miner(sim).at.y + 8};
  constexpr core::Size size{24, 8};
  for (std::int32_t x = 0; x < 5; ++x) sim.order({1, 0, Kind::join, above(ground(2, 4 * x - 8))});
  for (std::uint32_t number = 1; number <= 6; ++number)
    sim.order({2, number, Kind::clear, corner, Tile::air, size});
  run(sim, 20000);
  waken(sim);
  for (std::uint32_t number = 1; number <= 6; ++number) CHECK(sim.person(number)->jobs.empty());
  // Someone going home may build in what another has cleared, so not quite all of it
  CHECK(leftIn(sim, corner, size) <= size.wide * size.tall / 20);
}

TEST_CASE("a room of no size, or too big, or too far away is refused") {
  using Limits = std::numeric_limits<std::int32_t>;
  constexpr auto most = core::longestSide;
  Sim sim(1);
  const auto before = sim.hash();
  for (const auto size : {core::Size{}, core::Size{0, 3}, core::Size{3, 0}, core::Size{-1, 3},
                          core::Size{most + 1, 1}, core::Size{1, Limits::max()}})
    CHECK_FALSE(sim.order({1, 1, Kind::clear, {0, 30}, Tile::air, size}));
  CHECK_FALSE(sim.order({1, 1, Kind::clear, {Limits::max(), 0}, Tile::air, {2, 2}}));
  CHECK(sim.hash() == before);
  CHECK(sim.order({1, 1, Kind::clear, {core::World::reach - 1, 0}, Tile::air, {most, most}}));
  settle(sim); // which is given up on
}

TEST_CASE("a level tunnel through caves can be walked from end to end") {
  std::int32_t open = 0;
  for (std::uint64_t seed = 1; seed <= 20; ++seed) {
    for (const auto down : {15, 40, 90}) {
      for (const auto tall : {1, 3}) {
        CAPTURE(seed);
        CAPTURE(down);
        CAPTURE(tall);
        Sim sim(seed);
        const Point corner{-20, miner(sim).at.y + down};
        const core::Size size{50, tall};
        open += holesUnder(sim, corner, size);
        sim.order({1, 1, Kind::clear, corner, Tile::air, size});
        finishAll(sim);
        CHECK(leftIn(sim, corner, size) == 0);
        CHECK(holesUnder(sim, corner, size) == 0);
        const auto floor = corner.y + tall - 1;
        core::Search search;
        const Point end{corner.x + size.wide - 1, floor};
        const auto way = search.find(sim.land(), {corner.x, floor}, end, [&](Point at) { return at == end; });
        CHECK(way.value_or(std::vector<core::Step>{}).size() == 49);
      }
    }
  }
  CHECK(open > 100); // so there were caves to cross
}

TEST_CASE("a tunnel that starts in a cave, before they've anything to place, still gets all of its floor") {
  // They start in a cave with nothing to place, so they have to come back for the first of it
  Sim sim(3);
  const Point corner{-20, miner(sim).at.y + 15};
  constexpr core::Size size{50, 1};
  REQUIRE_FALSE(core::stands(sim.land(), corner));
  sim.order({1, 1, Kind::clear, corner, Tile::air, size});
  sim.tick();
  while (!idle(sim) && sim.now() < 20000) {
    // Stopping and carrying on at any point makes no difference
    if (sim.now() % 7 == 0) {
      auto again = Sim::load(sim.save());
      const bool loaded = again && again->hash() == sim.hash();
      REQUIRE(loaded);
      if (again) sim = std::move(*again);
    }
    sim.tick();
  }
  REQUIRE(idle(sim));
  CHECK(holesUnder(sim, corner, size) == 0);
}

TEST_CASE("a tree trunk where the floor should be is cut and filled in") {
  Sim sim(1);
  const Point corner{4, miner(sim).at.y + 10};
  constexpr core::Size size{8, 2};
  const Point trunk{corner.x + 4, corner.y + size.tall};
  sim.land().set(trunk.x, trunk.y, Tile::trunk, 2);
  sim.order({1, 1, Kind::clear, corner, Tile::air, size});
  finishAll(sim);
  CHECK(holesUnder(sim, corner, size) == 0);
  CHECK(miner(sim).carried.has(Tile::trunk));
}

namespace {

void give(Sim& sim, std::uint32_t number, int slotfuls = 1) {
  for (int i = 0; i < slotfuls; ++i) sim.order({sim.now() + 1, number, Kind::give, {}, Tile::ladder});
  sim.tick();
}

int laddersIn(Sim& sim, Point corner, core::Size size) {
  int ladders = 0;
  for (auto y = corner.y; y < corner.y + size.tall; ++y) {
    for (auto x = corner.x; x < corner.x + size.wide; ++x)
      ladders += sim.land().front(x, y) == Tile::ladder ? 1 : 0;
  }
  return ladders;
}

std::uint32_t ladders(const Sim& sim, std::uint32_t number = 1) {
  return sim.person(number)->carried.count(Tile::ladder);
}

}

TEST_CASE("someone with ladders goes down a shaft and climbs out, and anyone can use what they leave") {
  constexpr std::int32_t deep = 9;
  Sim sim(1);
  const auto chest = intoPit(sim, 1, deep);
  line(sim, 1, deep, Tile::bedrock);
  give(sim, 1);
  sim.order({sim.now() + 1, 1, Kind::walk, chest});
  settle(sim);
  CHECK(miner(sim).at == chest);
  const Point top{pitLeft, ground(1, pitLeft).y};
  CHECK(laddersIn(sim, top, {1, deep}) == deep - 1); // and a step up at the top
  CHECK(ladders(sim) == 11 - deep);

  const auto land = sim.land().hash();
  const Point bottom{pitLeft, top.y + deep - 1};
  sim.order({sim.now() + 1, 0, Kind::join, above(ground(1, 8))});
  sim.order({sim.now() + 2, 2, Kind::walk, bottom});
  run(sim, 200);
  CHECK(sim.person(2)->at == bottom);
  sim.order({sim.now() + 1, 2, Kind::walk, chest});
  run(sim, 200);
  CHECK(sim.person(2)->at == chest);
  // They can stop partway, and stay there
  const Point middle{pitLeft, top.y + 4};
  sim.order({sim.now() + 1, 2, Kind::walk, middle});
  run(sim, 200);
  CHECK(sim.person(2)->at == middle);
  CHECK(sim.land().hash() == land);
}

TEST_CASE("with ladders they mend a way that's there and dig nothing, and after that it's open") {
  Sim sim(1);
  constexpr std::int32_t deep = 9, along = 15;
  const auto top = ground(1, pitLeft).y;
  pit(sim, pitLeft, 1, top, deep);
  pit(sim, pitLeft, along, top + deep - 1, 1); // off to the side at the bottom, away from the chest
  const Point end{pitLeft + along - 1, top + deep - 1};
  sim.order({1, 1, Kind::walk, end});
  sim.tick();
  give(sim, 1);
  settle(sim);
  REQUIRE(miner(sim).at == end);
  REQUIRE(ladders(sim) == 10);

  sim.order({sim.now() + 1, 1, Kind::walk, sim.chestAt()});
  settle(sim);
  CHECK(miner(sim).at == sim.chestAt());
  CHECK(carries(sim) == ladders(sim)); // so they dug nothing
  CHECK(ladders(sim) == 10 - laddersIn(sim, {pitLeft, top}, {1, deep}));
  CHECK(ladders(sim) < 10);
  const auto land = sim.land().hash();
  for (const auto to : {end, sim.chestAt()}) {
    sim.order({sim.now() + 1, 1, Kind::walk, to});
    settle(sim);
    CHECK(miner(sim).at == to);
  }
  CHECK(sim.land().hash() == land);
}

TEST_CASE("what they put down to get somewhere they take back, but not while they're told to be there") {
  for (std::uint64_t seed = 1; seed <= 6; ++seed) {
    CAPTURE(seed);
    Sim sim(seed);
    // Somewhere high up, with nothing under it to climb
    const auto top = ground(seed, 20).y - 7;
    for (auto x = 18; x <= 22; ++x) sim.land().set(x, top, Tile::bedrock, 2);
    const auto left = [&] { // of theirs, against the sky
      int count = 0;
      for (auto x = 0; x < 45; ++x) {
        for (auto y = top - 12; y < top + 20; ++y)
          count += sim.land().front(x, y) != Tile::air && sim.land().back(x, y) == Tile::air &&
                   sim.land().changedBy(x, y) == 1;
      }
      return count;
    };
    for (int i = 0; i < 3; ++i) sim.order({1, 1, Kind::give, {}, i == 0 ? Tile::ladder : Tile::earth});
    sim.order({1, 1, Kind::walk, {20, top - 1}});
    finishAll(sim);
    CHECK(miner(sim).at == Point{20, top - 1});
    const auto put = left();
    CHECK(put > 0);
    run(sim, 200);
    CHECK(left() == put);
    sim.order({sim.now() + 1, 1, Kind::dig, ground(seed, 30)}); // and then they're done up there
    finishAll(sim);
    CHECK(left() == 0);
  }
}

TEST_CASE("they walk as far as they can before they build the rest of a way, and not up into the sky") {
  for (std::uint64_t seed = 1; seed <= 6; ++seed) {
    CAPTURE(seed);
    Sim sim(seed);
    sim.order({1, 1, Kind::give, {}, Tile::earth});
    finishAll(sim);
    // A cliff across the way, too high to step up
    constexpr std::int32_t cliff = 40, high = 5;
    for (auto x = cliff; x < cliff + 30; ++x) {
      const auto top = core::surface(seed, cliff) - high;
      for (auto y = top - 20; y < core::surface(seed, x) + 2; ++y)
        sim.land().set(x, y, y < top ? Tile::air : Tile::stone, 99);
    }
    const Point up{cliff + 15, core::surface(seed, cliff) - high - 1};
    sim.order({sim.now() + 1, 1, Kind::walk, up});
    finishAll(sim);
    CHECK(miner(sim).at == up);
    for (auto x = -20; x < cliff + 30; ++x) {
      for (auto y = core::surface(seed, x) - 40; y < core::surface(seed, x); ++y) {
        if (sim.land().changedBy(x, y) != 1 || !core::kind(sim.land().front(x, y)).solid) continue;
        CHECK(x >= cliff - 8);
        CHECK(y >= core::surface(seed, x) - 3);
      }
    }
  }
}

TEST_CASE("a shaft cleared with ladders is climbed out of, and the ladders are still there after") {
  for (std::uint64_t seed = 1; seed <= 12; ++seed) {
    CAPTURE(seed);
    Sim sim(seed);
    constexpr core::Size size{1, 30};
    const Point corner = ground(seed, 6);
    give(sim, 1, 4);
    sim.order({sim.now() + 1, 1, Kind::clear, corner, Tile::air, size});
    finishAll(sim);
    CHECK(ladders(sim) >= 10); // caves can take a few on the way down, and a trip for wood more
    // They may have come up again for something they put down above ground
    const Point from{corner.x, corner.y + size.tall - 1};
    sim.order({sim.now() + 1, 1, Kind::walk, from});
    finishAll(sim);
    CHECK(miner(sim).at == from);
    sim.order({sim.now() + 1, 1, Kind::walk, sim.chestAt()});
    finishAll(sim);
    CHECK(miner(sim).at == sim.chestAt());
    CHECK(laddersIn(sim, {corner.x - 12, corner.y - 12}, {24, 50}) ==
          static_cast<int>(40 - ladders(sim) - sim.chest().count(Tile::ladder))); // or left there on a trip
    CHECK(ladders(sim) < 40);
    // It's open both ways now. A tree they planted may grow meanwhile, so it's only what's below ground, by
    // the shaft.
    const auto below = [&] {
      std::vector<Tile> tiles;
      for (auto y = corner.y + 1; y < corner.y + size.tall + 12; ++y) {
        for (auto x = corner.x - 3; x <= corner.x + 3; ++x) tiles.push_back(sim.land().front(x, y));
      }
      return tiles;
    };
    const auto land = below();
    for (const auto to : {from, sim.chestAt()}) {
      sim.order({sim.now() + 1, 1, Kind::walk, to});
      finishAll(sim);
      CHECK(miner(sim).at == to);
    }
    CHECK(below() == land);
  }
}

TEST_CASE("clearing leaves ladders, and digging any part of one takes all of it down again") {
  Sim sim(1);
  const auto top = ground(1, pitLeft).y;
  pit(sim, pitLeft, 1, top, 4);
  for (auto y = top; y < top + 4; ++y) sim.land().set(pitLeft, y, Tile::ladder, 2);
  sim.order({1, 1, Kind::clear, {pitLeft, top}, Tile::air, {3, 4}});
  finishAll(sim);
  CHECK(laddersIn(sim, {pitLeft, top}, {3, 4}) == 4);
  CHECK(leftIn(sim, {pitLeft + 1, top}, {2, 4}) == 0);
  sim.order({sim.now() + 1, 1, Kind::dig, {pitLeft, top + 2}});
  finishAll(sim);
  CHECK(laddersIn(sim, {pitLeft, top}, {3, 4}) == 0);
  CHECK(ladders(sim) == 4);
}

TEST_CASE("a ladder is placed by order beside something solid or on from another, with nobody in the way") {
  Sim sim(1);
  const auto start = miner(sim).at;
  give(sim, 1);
  const Point at{start.x + 1, ground(1, start.x + 1).y - 1};
  sim.order({sim.now() + 1, 0, Kind::join, at});
  const Point high{at.x, at.y - 1};
  sim.order({sim.now() + 2, 1, Kind::place, high, Tile::ladder}); // nothing to hold on to yet
  sim.order({sim.now() + 2, 1, Kind::place, at, Tile::ladder});
  sim.order({sim.now() + 2, 1, Kind::place, high, Tile::ladder});
  run(sim, 2);
  settle(sim);
  CHECK(laddersIn(sim, high, {1, 2}) == 2);
  CHECK(ladders(sim) == 8);
  CHECK(sim.person(2)->at == at); // and they aren't lifted
}

TEST_CASE("they keep their ladders on a trip to make room, and leave them when told to unload") {
  Sim sim(1);
  give(sim, 1);
  const auto start = miner(sim).at;
  for (std::int32_t y = 0; y < 4; ++y) {
    for (std::int32_t x = 5; x < 35; ++x)
      sim.order({2, 1, Kind::dig, {start.x + x, core::surface(1, start.x + x) + y}});
  }
  while (sim.chest().total() == 0 && sim.now() < 20000) sim.tick();
  REQUIRE(sim.chest().total() > 0);
  CHECK(sim.chest().count(Tile::ladder) == 0);
  CHECK(ladders(sim) > 0);
  sim.order({sim.now() + 1, 1, Kind::stop, {}});
  sim.order({sim.now() + 2, 1, Kind::unload, {}});
  finishAll(sim);
  CHECK(ladders(sim) == 0);
  CHECK(sim.chest().count(Tile::ladder) > 0);
}

TEST_CASE("a bag full of ladders still makes room on a trip, and one that's full takes no more") {
  Sim sim(1);
  give(sim, 1, 12);
  CHECK(ladders(sim) == core::personSlots * core::mostInSlot);
  const auto at = ground(1, 3);
  sim.order({sim.now() + 1, 1, Kind::dig, at});
  settle(sim);
  CHECK(sim.land().front(at.x, at.y) == Tile::air);
  CHECK(ladders(sim) == ((core::personSlots - 1) / 2 - 1) * core::mostInSlot); // and a slot for food
  CHECK_FALSE(sim.order({sim.now() + 1, 1, Kind::give, {}}));
}

TEST_CASE("climbing with ladders carries on from a save at any tick") {
  Sim sim(1);
  const auto chest = intoPit(sim, 1, 12);
  give(sim, 1, 2);
  sim.order({sim.now() + 1, 1, Kind::walk, chest});
  sim.order({sim.now() + 1, 1, Kind::walk, {pitLeft, ground(1, pitLeft).y + 11}});
  sim.tick();
  while (!idle(sim) && sim.now() < 2000) {
    auto again = Sim::load(sim.save());
    REQUIRE(again.has_value());
    if (again) {
      again->tick();
      sim.tick();
      REQUIRE(again->hash() == sim.hash());
    }
  }
  CHECK(idle(sim));
}

namespace {

/** Puts a wall of rock beside them, a tile at a time, and has them dig it all */
void digRock(Sim& sim, int count, Tile what = Tile::stone) {
  const Point beside{miner(sim).at.x + 1, miner(sim).at.y};
  for (int i = 0; i < count; ++i) {
    sim.land().set(beside.x, beside.y, what, 2);
    sim.order({sim.now() + 1, 1, Kind::dig, beside});
    settle(sim);
  }
}

void giveOf(Sim& sim, Tile what) {
  sim.order({sim.now() + 1, 1, Kind::give, {}, what});
  sim.tick();
}

}

TEST_CASE("stone is slow by hand, and quick once they've made a pickaxe, which wears out") {
  Sim sim(1);
  giveOf(sim, Tile::trunk);
  auto before = sim.now();
  digRock(sim, 1);
  const auto byHand = sim.now() - before;
  digRock(sim, 2);
  CHECK(miner(sim).carried.tool() == core::Tool::hands); // they've only just got enough stone
  digRock(sim, 1);
  CHECK(miner(sim).carried.tool() == core::Tool::stone);
  CHECK(miner(sim).carried.uses() == core::kind(core::Tool::stone).uses - 1);
  CHECK(miner(sim).carried.count(Tile::trunk) == 10 - core::woodInTool);
  before = sim.now();
  digRock(sim, 1);
  CHECK(byHand > 4 * (sim.now() - before));
  const auto uses = miner(sim).carried.uses();
  sim.order({sim.now() + 1, 1, Kind::dig, ground(1, -2)});
  settle(sim);
  CHECK(miner(sim).carried.uses() == uses); // earth does it no harm
  while (miner(sim).carried.uses() > 1) digRock(sim, 1);
  digRock(sim, 1);
  CHECK(miner(sim).carried.tool() == core::Tool::hands);
}

TEST_CASE("they make the best pickaxe they can") {
  for (const auto& [ore, tool] : {std::pair{Tile::stone, core::Tool::stone},
                                  {Tile::copper, core::Tool::copper},
                                  {Tile::iron, core::Tool::iron}}) {
    Sim sim(1);
    for (const auto what : {Tile::trunk, Tile::stone, Tile::bench, ore}) giveOf(sim, what);
    digRock(sim, 1);
    CHECK(miner(sim).carried.tool() == tool);
  }
}

TEST_CASE("with no slot for a pickaxe they go and unload, then make one and carry on") {
  Sim sim(1);
  for (const auto what : {Tile::trunk, Tile::stone, Tile::coal, Tile::ladder, Tile::ladder, Tile::ladder,
                          Tile::ladder, Tile::ladder})
    giveOf(sim, what);
  REQUIRE(miner(sim).carried.emptySlots() == 0);
  sim.order({sim.now() + 1, 1, Kind::place, {miner(sim).at.x - 1, miner(sim).at.y}, Tile::stone});
  settle(sim); // which leaves room for the stone, but not for a pickaxe
  const Point deep{miner(sim).at.x + 3, miner(sim).at.y + 30};
  sim.land().set(deep.x, deep.y, Tile::stone, 2);
  sim.order({sim.now() + 1, 1, Kind::dig, deep});
  settle(sim);
  CHECK(sim.land().front(deep.x, deep.y) == Tile::air);
  CHECK(miner(sim).carried.tool() == core::Tool::stone);
  CHECK(sim.chest().count(Tile::ladder) > 0);
  CHECK(miner(sim).carried.emptySlots() > 0); // the ladders they kept left room to dig
}

TEST_CASE("cutting a tree at its foot brings all of it down") {
  Sim sim(1);
  std::int32_t x = 1;
  while (sim.land().front(x, ground(1, x).y - 1) != Tile::trunk) ++x;
  const auto foot = above(ground(1, x));
  std::uint32_t tall = 0;
  while (sim.land().front(x, foot.y - static_cast<std::int32_t>(tall)) == Tile::trunk) ++tall;
  REQUIRE(tall >= 3);
  sim.order({1, 1, Kind::dig, foot});
  settle(sim);
  CHECK(miner(sim).carried.count(Tile::trunk) == tall);
  CHECK(sim.land().front(x, foot.y - 1) == Tile::air);
  CHECK_FALSE(miner(sim).carried.has(Tile::leaves));
  const auto top = foot.y - static_cast<std::int32_t>(tall) + 1;
  for (const auto& leaf : core::crown) CHECK(sim.land().front(x + leaf.across, top + leaf.down) == Tile::air);
}

namespace {

/** Somewhere on the ground with no tree near, where fruit can be planted */
Point clearing(Sim& sim) {
  for (std::int32_t x = 6;; ++x) {
    bool open = true;
    for (auto near = x - 3; near <= x + 3; ++near) open = open && !sim.treeIn(near);
    if (open) return above(ground(1, x));
  }
}

/** Has them plant one there */
void plant(Sim& sim, Point at) {
  giveOf(sim, Tile::fruit);
  sim.order({sim.now() + 1, 1, Kind::place, at, Tile::fruit});
  settle(sim);
}

constexpr int longestGrowing = 6000;

}

namespace {

/** Plants a row of grain, from a place on */
void sowRow(Sim& sim, Point from, std::int32_t wide) {
  giveOf(sim, Tile::grain);
  for (std::int32_t x = from.x; x < from.x + wide; ++x)
    sim.order({sim.now() + 1, 1, Kind::place, above(ground(1, x)), Tile::grain});
  settle(sim);
}

}

TEST_CASE("grain is planted side by side, ripens in 7 to 8 minutes, and gives 4 for each") {
  Sim sim(1);
  const auto at = clearing(sim);
  sowRow(sim, at, 2);
  const auto next = above(ground(1, at.x + 1));
  CHECK(sim.land().front(at.x, at.y) == Tile::sprout);
  CHECK(sim.land().front(next.x, next.y) == Tile::sprout);
  CHECK(miner(sim).carried.count(Tile::grain) == core::mostInSlot - 2);
  CHECK(sim.growing().size() == 2);
  const auto again = Sim::load(sim.save());
  REQUIRE(again.has_value());
  if (again) CHECK(again->hash() == sim.hash());
  run(sim, 8000);
  CHECK(sim.land().front(at.x, at.y) == Tile::sprout);
  run(sim, 1700);
  CHECK(sim.land().front(at.x, at.y) == Tile::grain);
  CHECK(sim.land().front(next.x, next.y) == Tile::grain);
  CHECK(sim.growing().empty());
  const auto had = miner(sim).carried.count(Tile::grain);
  sim.order({sim.now() + 1, 1, Kind::dig, at});
  settle(sim);
  CHECK(sim.land().front(at.x, at.y) == Tile::air);
  CHECK(miner(sim).carried.count(Tile::grain) == had + core::harvest);
}

TEST_CASE("grain that isn't ripe gives back the one that was planted, and so does digging out what it's in") {
  Sim sim(1);
  const auto at = clearing(sim);
  sowRow(sim, at, 2);
  const auto next = above(ground(1, at.x + 1));
  const auto had = miner(sim).carried.count(Tile::grain);
  sim.order({sim.now() + 1, 1, Kind::dig, at});
  sim.order({sim.now() + 1, 1, Kind::dig, {next.x, next.y + 1}});
  settle(sim);
  CHECK(sim.land().front(next.x, next.y) == Tile::air);
  CHECK(miner(sim).carried.count(Tile::grain) == had + 2);
  CHECK(sim.growing().empty());
}

TEST_CASE("grain only grows in earth, under open sky, and nobody has a sprout") {
  Sim sim(1);
  giveOf(sim, Tile::grain);
  const auto at = clearing(sim);
  sim.land().set(at.x, at.y + 1, Tile::stone, 2);
  sim.order({sim.now() + 1, 1, Kind::place, at, Tile::grain});
  settle(sim);
  CHECK(sim.land().front(at.x, at.y) == Tile::air);
  sim.land().set(at.x, at.y + 1, Tile::earth, 2);
  sim.land().set(at.x, at.y - 4, Tile::earth, 2); // a roof over it
  sim.order({sim.now() + 1, 1, Kind::place, at, Tile::grain});
  settle(sim);
  CHECK(sim.land().front(at.x, at.y) == Tile::air);
  CHECK_FALSE(sim.order({sim.now() + 1, 1, Kind::give, {}, Tile::sprout}));
}

TEST_CASE("wild grain stands on the surface, and is where the first seed comes from") {
  for (std::uint64_t seed = 1; seed <= 6; ++seed) {
    CAPTURE(seed);
    Sim sim(seed);
    std::optional<Point> nearest;
    int all = 0;
    for (std::int32_t x = -512; x <= 512; ++x) {
      const Point at{x, core::surface(seed, x) - 1};
      if (sim.land().front(x, at.y) != Tile::grain) continue;
      ++all;
      CHECK(std::abs(x) >= core::wildFrom);
      CHECK(sim.land().front(x, at.y + 1) == Tile::earth);
      if (!nearest || std::abs(x) < std::abs(nearest->x)) nearest = at;
    }
    CHECK(all >= 6);
    CHECK(all <= 48);
    REQUIRE(nearest.has_value());
    sim.order({1, 1, Kind::dig, nearest.value_or(Point{})});
    settle(sim);
    CHECK(sim.person(1)->carried.count(Tile::grain) == core::harvest);
  }
}

namespace {

/** Has the first miner see to a field, until they've nothing to do */
void farm(Sim& sim, Point corner, std::int32_t wide) {
  REQUIRE(sim.order({sim.now() + 1, 1, Kind::field, corner, Tile::air, {wide, 1}}));
  settle(sim);
}

/** How many columns of a field have a tile in them */
int columnsOf(Sim& sim, Point corner, std::int32_t wide, Tile what) {
  int count = 0;
  for (auto x = corner.x; x < corner.x + wide; ++x) count += sim.land().front(x, corner.y) == what ? 1 : 0;
  return count;
}

}

TEST_CASE("a field is planted, and harvested once half of it is ripe, planted again, and the rest brought") {
  Sim sim(1);
  const auto corner = clearing(sim);
  constexpr std::int32_t wide = 5;
  giveOf(sim, Tile::grain);
  farm(sim, corner, wide);
  CHECK(columnsOf(sim, corner, wide, Tile::sprout) == wide);
  REQUIRE(sim.goals().size() == 1);
  CHECK(sim.goals().front().done());
  CHECK_FALSE(sim.goals().front().broken);
  const auto again = Sim::load(sim.save());
  REQUIRE(again.has_value());
  if (again) CHECK(again->hash() == sim.hash());

  // Told to see to it all the time, they leave it be until half of it is ripe
  bool someRipe = false, early = false;
  for (int i = 0; i < 12000 && 2 * columnsOf(sim, corner, wide, Tile::grain) < wide; ++i) {
    if (miner(sim).jobs.empty()) sim.order({sim.now() + 1, 1, Kind::field, corner, Tile::air, {wide, 1}});
    sim.tick();
    const auto growing = columnsOf(sim, corner, wide, Tile::sprout);
    const auto ripe = columnsOf(sim, corner, wide, Tile::grain);
    someRipe |= growing > 0 && ripe > 0;
    early |= growing + ripe < wide;
  }
  CHECK(someRipe);
  CHECK_FALSE(early);
  const auto ripe = columnsOf(sim, corner, wide, Tile::grain);
  CHECK(ripe < wide);
  CHECK(sim.goals().front().broken);
  // With only that to do, or they'd take some along as food for the next
  sim.order({sim.now() + 1, 1, Kind::stop, {}});
  farm(sim, corner, wide);
  CHECK(columnsOf(sim, corner, wide, Tile::air) == 0);
  CHECK_FALSE(sim.goals().front().broken);
  CHECK(sim.chest().count(Tile::grain) >= static_cast<std::uint32_t>(ripe) * (core::harvest - 1));
  CHECK_FALSE(miner(sim).carried.has(Tile::grain));
}

TEST_CASE("a field is made level first, and what grows there or is over it goes") {
  Sim sim(1);
  const auto corner = clearing(sim);
  constexpr std::int32_t wide = 5;
  const auto set = [&](std::int32_t x, std::int32_t y, Tile what) { sim.land().set(x, y, what, 2); };
  for (auto x = corner.x; x < corner.x + wide; ++x) {
    set(x, corner.y, Tile::air);
    set(x, corner.y + 1, Tile::earth);
  }
  set(corner.x, corner.y, Tile::earth);         // a bump
  set(corner.x + 1, corner.y + 1, Tile::air);   // a hole
  set(corner.x + 2, corner.y + 1, Tile::stone); // where nothing grows
  set(corner.x + 3, corner.y, Tile::sapling);
  set(corner.x + 4, corner.y - 4, Tile::earth); // in the way of the light
  giveOf(sim, Tile::grain);
  farm(sim, corner, wide);
  CHECK(columnsOf(sim, corner, wide, Tile::sprout) == wide);
  for (auto x = corner.x; x < corner.x + wide; ++x) CHECK(sim.land().front(x, corner.y + 1) == Tile::earth);
}

TEST_CASE("a field can go out over lower ground, and gets a floor of earth there") {
  Sim sim(2);
  const Point corner{8, core::surface(2, 8) - 1}; // the ground is 4 lower at the far end
  constexpr std::int32_t wide = 12;
  REQUIRE(core::surface(2, corner.x + wide) >= corner.y + 4);
  giveOf(sim, Tile::grain);
  giveOf(sim, Tile::grain);
  farm(sim, corner, wide);
  CHECK(columnsOf(sim, corner, wide, Tile::sprout) == wide);
}

TEST_CASE("with no seed in the chest they go and look for wild grain, and plant what they find") {
  for (std::uint64_t seed = 1; seed <= 4; ++seed) {
    CAPTURE(seed);
    Sim sim(seed);
    // Past what's cleared around the chest, wherever the ground is by then
    const Point corner{6, core::surface(seed, 6) - 1};
    REQUIRE(sim.order({1, 1, Kind::field, corner, Tile::air, {4, 1}}));
    int most = 0;
    for (int i = 0; i < 12000 && most < 4; ++i) {
      sim.tick();
      if (i % 20 == 0) most = std::max(most, columnsOf(sim, corner, 4, Tile::sprout));
    }
    CHECK(most == 4);
  }
}

TEST_CASE("seed for a field comes from the chest if there's any, and more than a slot of it") {
  Sim sim(1);
  const auto corner = clearing(sim);
  giveOf(sim, Tile::grain);
  giveOf(sim, Tile::grain);
  sim.order({sim.now() + 1, 1, Kind::unload, {}});
  settle(sim);
  REQUIRE(sim.chest().count(Tile::grain) == 2 * core::mostInSlot);
  farm(sim, corner, 12);
  CHECK(columnsOf(sim, corner, 12, Tile::sprout) == 12);
}

TEST_CASE("nothing is built over a field, dug under it or planted in it, and clearing it is the way to be "
          "rid of it") {
  Sim sim(1);
  const auto corner = clearing(sim);
  giveOf(sim, Tile::grain);
  farm(sim, corner, 4);
  const auto& field = sim.goals().front().goal;
  const auto part = [](core::Job::Kind kind, Point at, core::Size size) {
    return core::Job{.kind = kind, .at = at, .material = Tile::earth, .corner = at, .size = size};
  };
  const Point beside{corner.x + 4, corner.y};
  CHECK_FALSE(field.clashes(part(core::Job::Kind::field, beside, {4, 1})));
  CHECK(field.clashes(part(core::Job::Kind::field, {corner.x + 3, corner.y}, {4, 1})));
  // A wall may stand right by it, and not in it
  CHECK_FALSE(field.clashes(part(core::Job::Kind::home, {beside.x + 1, corner.y - 2}, {3, 3})));
  CHECK(field.clashes(part(core::Job::Kind::home, {beside.x, corner.y - 2}, {3, 3})));
  CHECK(part(core::Job::Kind::shaft, {corner.x, corner.y + 1}, {1, 8}).clashes(field));
  CHECK_FALSE(part(core::Job::Kind::shaft, {corner.x, corner.y + 2}, {1, 8}).clashes(field));

  CHECK(sim.preview({sim.now() + 1, 1, Kind::field, {-2, corner.y}, Tile::air, {4, 1}}).why ==
        core::Refusal::chest);
  sim.order({sim.now() + 1, 1, Kind::clear, corner, Tile::air, {4, 1}});
  settle(sim);
  CHECK(sim.goals().empty());
  CHECK(columnsOf(sim, corner, 4, Tile::air) == 4);
}

TEST_CASE("fruit goes in the earth and nowhere else, and nobody has a sapling") {
  Sim sim(1);
  giveOf(sim, Tile::fruit);
  const auto beside = clearing(sim);
  REQUIRE(sim.land().front(beside.x, beside.y) == Tile::air);
  const Point under{beside.x, beside.y + 1};
  REQUIRE(sim.land().front(under.x, under.y) == Tile::earth);
  sim.land().set(under.x, under.y, Tile::stone, 2);
  sim.order({sim.now() + 1, 1, Kind::place, beside, Tile::fruit});
  settle(sim);
  CHECK(sim.land().front(beside.x, beside.y) == Tile::air);
  CHECK(miner(sim).carried.count(Tile::fruit) == core::mostInSlot);
  sim.land().set(under.x, under.y, Tile::earth, 2);
  sim.order({sim.now() + 1, 1, Kind::place, beside, Tile::fruit});
  settle(sim);
  CHECK(sim.land().front(beside.x, beside.y) == Tile::sapling);
  CHECK(miner(sim).carried.count(Tile::fruit) == core::mostInSlot - 1);
  for (const auto kind : {Kind::give, Kind::place, Kind::fetch})
    CHECK_FALSE(sim.order({sim.now() + 1, 1, kind, beside, Tile::sapling}));
}

namespace {

std::uint32_t fruitAt(Sim& sim, Point at) { return sim.land().lying(at.x, at.y, Tile::fruit); }

/** The foot of the first tree from a column on with ripe fruit on it */
Point fruitTree(Sim& sim, std::int32_t from) {
  for (auto x = from;; ++x) {
    if (const auto foot = sim.treeIn(x); foot && sim.fruitOn(*foot)) return *foot;
  }
}

/** All that lies within a few tiles */
std::uint32_t fruitBy(Sim& sim, Point at) {
  std::uint32_t sum = 0;
  for (auto x = at.x - 3; x <= at.x + 3; ++x) {
    for (auto y = at.y - 12; y <= at.y + 12; ++y) sum += fruitAt(sim, {x, y});
  }
  return sum;
}

}

TEST_CASE("a tree that's cut drops its fruit, which someone else can pick up and carry off") {
  Sim sim(1);
  const auto foot = fruitTree(sim, 6);
  const auto before = fruitBy(sim, foot);
  CHECK(before >= core::mostUnder); // as nobody has been here
  sim.order({1, 0, Kind::join, {foot.x - 5, foot.y - 5}});
  sim.order({1, 1, Kind::dig, foot});
  settle(sim);
  CHECK(sim.land().front(foot.x, foot.y) == Tile::sapling); // which was one of them
  const auto left = fruitBy(sim, foot);
  CHECK(left >= before + 1);
  CHECK(left <= before + 2);
  CHECK_FALSE(miner(sim).carried.has(Tile::fruit));
  for (auto across = foot.x - 1; across <= foot.x + 1; ++across) {
    const Point at{across, sim.land().rowUnder(across, foot.y - 5)};
    sim.order({sim.now() + 1, 2, Kind::pick, at});
  }
  run(sim, 200);
  CHECK(sim.person(2)->carried.count(Tile::fruit) == left);
  CHECK(fruitBy(sim, foot) == 0);
  sim.order({sim.now() + 1, 2, Kind::unload, {}});
  run(sim, 200);
  CHECK(sim.chest().count(Tile::fruit) == left);
}

TEST_CASE(
    "someone told to pick up more than they've room for unloads first, and nothing there is nothing to do") {
  Sim sim(1);
  const auto at = above(ground(1, 3));
  sim.land().let(at.x, at.y, Tile::fruit, 4);
  sim.land().let(at.x, at.y, Tile::coal, 2);
  for (std::uint32_t i = 0; i < core::personSlots; ++i) giveOf(sim, Tile::earth);
  REQUIRE(miner(sim).carried.emptySlots() == 0);
  sim.order({sim.now() + 1, 1, Kind::pick, at});
  settle(sim);
  CHECK(sim.chest().count(Tile::earth) == core::personSlots * core::mostInSlot);
  CHECK(miner(sim).carried.count(Tile::fruit) >= 4); // and some to take along, as they passed the chest
  CHECK(miner(sim).carried.count(Tile::coal) == 2);
  CHECK(sim.land().lying(at.x, at.y, Tile::fruit) == 0);
  const auto had = carries(sim);
  sim.order({sim.now() + 1, 1, Kind::pick, at});
  settle(sim);
  CHECK(carries(sim) == had);
}

TEST_CASE("whoever builds where fruit lies picks it up, and with no room it ends up on top") {
  for (const bool full : {false, true}) {
    CAPTURE(full);
    Sim sim(1);
    const auto at = clearing(sim);
    REQUIRE(sim.land().front(at.x, at.y) == Tile::air);
    const auto before = fruitAt(sim, at);
    sim.land().let(at.x, at.y, Tile::fruit, 3);
    giveOf(sim, Tile::earth);
    if (full) {
      for (std::uint32_t i = 0; i < core::personSlots; ++i) giveOf(sim, Tile::earth);
    }
    sim.order({sim.now() + 1, 1, Kind::place, at, Tile::earth});
    settle(sim);
    CHECK(sim.land().front(at.x, at.y) == Tile::earth);
    CHECK(fruitAt(sim, at) == 0);
    CHECK(miner(sim).carried.count(Tile::fruit) + fruitAt(sim, above(at)) == before + 3);
    CHECK((fruitAt(sim, above(at)) > 0) == full);
  }
}

TEST_CASE("someone who digs under a tree has its fruit fall in, and it drops more there") {
  Sim sim(1);
  const auto foot = fruitTree(sim, 6);
  const Point lies{foot.x + 1, sim.land().rowUnder(foot.x + 1, foot.y - 4)};
  REQUIRE(fruitAt(sim, lies) == core::mostUnder);
  sim.land().pickUp(lies.x, lies.y, Tile::fruit, 1); // so that there's room for one more
  sim.order({1, 1, Kind::dig, {lies.x, lies.y + 1}});
  settle(sim);
  CHECK(fruitAt(sim, lies) == 0);
  CHECK(fruitAt(sim, {lies.x, lies.y + 1}) == 1);
  run(sim, 4200);
  CHECK_FALSE(sim.fruitOn(foot));
  CHECK(fruitAt(sim, {lies.x, lies.y + 1}) == 2);
}

TEST_CASE("trees that nobody touches stay as they are, and nothing about them is kept") {
  Sim sim(1);
  run(sim, 8400); // they only eat what's worth going for
  const auto far = fruitTree(sim, 400);
  CHECK(fruitBy(sim, far) >= core::mostUnder);
  CHECK(sim.land().changes(core::World::placeOf(far.x, far.y)) == 0);
}

TEST_CASE("a sapling becomes a tree of its planter's, with leaves, which can be cut like any other") {
  Sim sim(1);
  const auto at = clearing(sim);
  plant(sim, at);
  REQUIRE(sim.land().front(at.x, at.y) == Tile::sapling);
  REQUIRE(sim.growing().size() == 1);
  run(sim, 3000);
  CHECK(sim.land().front(at.x, at.y) == Tile::sapling);
  run(sim, longestGrowing - 3000);
  CHECK(sim.growing().empty());
  CHECK(sim.treeIn(at.x) == at);
  auto top = at.y;
  while (sim.land().front(at.x, top - 1) == Tile::trunk) --top;
  CHECK(at.y - top + 1 >= core::shortest);
  CHECK(at.y - top + 1 <= core::tallest);
  for (const auto& leaf : core::crown) {
    CHECK(sim.land().front(at.x + leaf.across, top + leaf.down) == Tile::leaves);
    CHECK(sim.land().changedBy(at.x + leaf.across, top + leaf.down) == 1);
  }
  const auto wood = miner(sim).carried.count(Tile::trunk);
  sim.order({sim.now() + 1, 1, Kind::dig, at});
  settle(sim);
  CHECK(miner(sim).carried.count(Tile::trunk) == wood + static_cast<std::uint32_t>(at.y - top + 1));
}

TEST_CASE("a sapling that's cut early, or loses its earth, is given back and never grows") {
  for (const std::int32_t down : {0, 1}) {
    Sim sim(1);
    const auto at = clearing(sim);
    plant(sim, at);
    REQUIRE(miner(sim).carried.count(Tile::fruit) == core::mostInSlot - 1);
    sim.order({sim.now() + 1, 1, Kind::dig, {at.x, at.y + down}});
    settle(sim);
    CHECK(miner(sim).carried.count(Tile::fruit) == core::mostInSlot);
    CHECK(sim.growing().empty());
    run(sim, longestGrowing);
    CHECK(sim.land().front(at.x, at.y) == Tile::air);
  }
}

TEST_CASE("saplings aren't planted under a roof or near another, and wait to grow while they're covered") {
  Sim sim(1);
  const auto at = clearing(sim);
  const Point roof{at.x, at.y - 4};
  sim.land().set(roof.x, roof.y, Tile::stone, 2);
  plant(sim, at);
  CHECK(sim.land().front(at.x, at.y) == Tile::air);
  sim.land().set(roof.x, roof.y, Tile::air, 2);
  plant(sim, at);
  REQUIRE(sim.land().front(at.x, at.y) == Tile::sapling);
  const auto beside = above(ground(1, at.x + 2));
  plant(sim, beside);
  CHECK(sim.land().front(beside.x, beside.y) == Tile::air);
  sim.land().set(roof.x, roof.y, Tile::stone, 2);
  run(sim, longestGrowing);
  CHECK(sim.land().front(at.x, at.y) == Tile::sapling);
  sim.land().set(roof.x, roof.y, Tile::air, 2);
  run(sim, 1000);
  CHECK(sim.treeIn(at.x) == at);
}

TEST_CASE("someone who cuts a tree plants another there, unless they're to dig there too") {
  for (const bool digsOn : {false, true}) {
    Sim sim(1);
    std::int32_t x = 6;
    while (!sim.treeIn(x)) ++x;
    const auto foot = above(ground(1, x));
    giveOf(sim, Tile::fruit);
    sim.order({sim.now() + 1, 1, Kind::dig, foot});
    if (digsOn) sim.order({sim.now() + 1, 1, Kind::dig, {foot.x, foot.y + 1}});
    settle(sim);
    CHECK(sim.land().front(foot.x, foot.y) == (digsOn ? Tile::air : Tile::sapling));
  }
}

TEST_CASE("saplings carry on growing from a save") {
  Sim sim(1);
  const auto at = clearing(sim);
  plant(sim, at);
  auto again = Sim::load(sim.save());
  REQUIRE(again.has_value());
  if (again) {
    CHECK(again->hash() == sim.hash());
    run(sim, longestGrowing);
    run(*again, longestGrowing);
    CHECK(again->hash() == sim.hash());
    CHECK(again->treeIn(at.x) == at);
  }
  // One on the list that isn't in the ground makes no sense
  plant(sim, clearing(sim));
  const auto growing = sim.growing().begin()->second.at;
  sim.land().set(growing.x, growing.y, Tile::air, 2);
  CHECK_FALSE(Sim::load(sim.save()).has_value());
}

TEST_CASE("leaves are walked through and built in, and dug for nothing") {
  Sim sim(1);
  const auto at = above(ground(1, miner(sim).at.x + 1));
  sim.land().set(at.x, at.y, Tile::leaves, 2);
  CHECK_FALSE(core::blocked(sim.land(), at));
  sim.order({1, 1, Kind::dig, at});
  settle(sim);
  CHECK(sim.land().front(at.x, at.y) == Tile::air);
  CHECK(carries(sim) == 0);
  sim.land().set(at.x, at.y, Tile::leaves, 2);
  giveOf(sim, Tile::earth);
  sim.order({sim.now() + 1, 1, Kind::place, at, Tile::earth});
  settle(sim);
  CHECK(sim.land().front(at.x, at.y) == Tile::earth);
}

TEST_CASE("deep down with a broken pickaxe and no wood, they go up for some, come back and carry on") {
  for (std::uint64_t seed = 1; seed <= 8; ++seed) {
    CAPTURE(seed);
    Sim sim(seed);
    const Point corner{4, miner(sim).at.y + 100}; // under all of the earth
    sim.order({1, 1, Kind::clear, corner, Tile::air, {14, 5}});
    bool went = false, made = false;
    for (int i = 0; i < 80000 && (i == 0 || !idle(sim)); ++i) {
      sim.tick();
      const auto& jobs = miner(sim).jobs;
      went |= !jobs.empty() && jobs.front().kind == core::Job::Kind::gather;
      made |= miner(sim).carried.tool() != core::Tool::hands;
    }
    REQUIRE(idle(sim));
    CHECK(went);
    CHECK(made);
    int left = 0;
    for (auto y = corner.y; y < corner.y + 5; ++y) {
      for (auto x = corner.x; x < corner.x + 14; ++x) left += core::blocked(sim.land(), {x, y}) ? 1 : 0;
    }
    CHECK(left == 0);
  }
}

TEST_CASE("in a land with no trees they carry on by hand, and nobody is stuck") {
  Sim sim(1);
  for (std::int32_t x = -400; x <= 400; ++x) {
    for (auto y = ground(1, x).y - 1; sim.land().front(x, y) == Tile::trunk; --y)
      sim.land().set(x, y, Tile::air, 2);
  }
  digRock(sim, 8);
  CHECK(miner(sim).carried.tool() == core::Tool::hands);
  CHECK(miner(sim).carried.count(Tile::stone) == 8);
}

TEST_CASE("going for wood and making a pickaxe carry on from a save at any tick") {
  Sim sim(6);
  sim.order({1, 1, Kind::clear, {4, miner(sim).at.y + 45}, Tile::air, {10, 4}});
  bool gathered = false, crafted = false;
  for (int i = 0; i < 60; ++i) {
    run(sim, 97);
    // And on to those that are soon over
    for (int j = 0; j < 97 && miner(sim).doing != core::Person::Doing::crafting; ++j) sim.tick();
    gathered |= std::ranges::contains(miner(sim).jobs, core::Job::Kind::gather, &core::Job::kind);
    crafted |= miner(sim).doing == core::Person::Doing::crafting;
    auto loaded = Sim::load(sim.save());
    REQUIRE(loaded.has_value());
    if (!loaded) return;
    run(sim, 50);
    run(*loaded, 50);
    CHECK(sim.hash() == loaded->hash());
  }
  CHECK(gathered);
  CHECK(crafted);
}

namespace {

int benches(Sim& sim, Point around, std::int32_t far) {
  int count = 0;
  for (auto y = around.y - far; y <= around.y + far; ++y) {
    for (auto x = around.x - far; x <= around.x + far; ++x) count += sim.land().front(x, y) == Tile::bench;
  }
  return count;
}

}

TEST_CASE("without a workbench or the wood for one, they make do with stone") {
  Sim sim(1);
  for (const auto what : {Tile::trunk, Tile::stone, Tile::copper}) giveOf(sim, what);
  digRock(sim, 1);
  CHECK(miner(sim).carried.tool() == core::Tool::stone);
}

TEST_CASE("deep down they put a bench down, make a copper pickaxe at it and take it along") {
  for (const bool made : {false, true}) { // from wood, or carried already
    CAPTURE(made);
    Sim sim(1);
    giveOf(sim, Tile::copper);
    if (made) giveOf(sim, Tile::bench);
    for (int i = 0; i < (made ? 1 : 3); ++i) giveOf(sim, Tile::trunk);
    const Point deep{miner(sim).at.x + 3, miner(sim).at.y + 40};
    for (const auto down : {0, 1}) sim.land().set(deep.x, deep.y + down, Tile::stone, 2);
    sim.order({sim.now() + 1, 1, Kind::dig, deep});
    int most = 0;
    for (int i = 0; i < 5000 && (i == 0 || !idle(sim)); ++i) {
      sim.tick();
      most = std::max(most, benches(sim, miner(sim).at, 2));
    }
    REQUIRE(idle(sim));
    CHECK(most == 1);
    CHECK(benches(sim, miner(sim).at, 50) == 0);
    CHECK(miner(sim).carried.tool() == core::Tool::copper);
    CHECK(miner(sim).carried.count(Tile::bench) >= 1); // more than one goes in the chest if they pass it
    CHECK(sim.land().front(deep.x, deep.y) == Tile::air);
  }
}

TEST_CASE("a bench that someone was told to place is used by anyone near, and stays") {
  Sim sim(1);
  for (const auto what : {Tile::trunk, Tile::copper, Tile::bench}) giveOf(sim, what);
  const Point spot{miner(sim).at.x - 1, core::surface(1, miner(sim).at.x - 1) - 1};
  sim.order({sim.now() + 1, 1, Kind::place, {spot.x, spot.y - 3}, Tile::bench}); // in the air, so it can't be
  sim.order({sim.now() + 1, 1, Kind::place, spot, Tile::bench});
  settle(sim);
  REQUIRE(sim.land().front(spot.x, spot.y) == Tile::bench);
  CHECK(miner(sim).carried.count(Tile::bench) == core::mostInSlot - 1);
  digRock(sim, 1);
  CHECK(miner(sim).carried.tool() == core::Tool::copper);
  CHECK(sim.land().front(spot.x, spot.y) == Tile::bench);
  sim.order({sim.now() + 1, 1, Kind::dig, spot});
  settle(sim);
  CHECK(miner(sim).carried.count(Tile::bench) == core::mostInSlot);
}

TEST_CASE("with ore in the chest they gather wood for a bench, and come to dig with copper") {
  Sim sim(2);
  giveOf(sim, Tile::copper);
  sim.order({sim.now() + 1, 1, Kind::unload, {}});
  sim.order({sim.now() + 1, 1, Kind::clear, {4, miner(sim).at.y + 45}, Tile::air, {30, 8}});
  bool copper = false, crafting = false;
  for (int i = 0; i < 40000 && (i == 0 || !idle(sim)); ++i) {
    sim.tick();
    copper |= miner(sim).carried.tool() == core::Tool::copper;
    const bool crafts = std::ranges::contains(miner(sim).jobs, core::Job::Kind::craft, &core::Job::kind);
    crafting |= crafts;
    if (!crafts) continue;
    auto loaded = Sim::load(sim.save()); // at every tick of it
    REQUIRE(loaded.has_value());
    if (!loaded) return;
    CHECK(sim.hash() == loaded->hash());
    sim = std::move(*loaded); // so the rest is played from the saved one
  }
  REQUIRE(idle(sim));
  CHECK(crafting);
  CHECK(copper);
}

namespace {

/** Has them cut trees until they've enough wood, or run out of trees near */
void cutFor(Sim& sim, std::uint32_t wood) {
  for (std::int32_t x = 1; x < 128 && miner(sim).carried.count(Tile::trunk) < wood; ++x) {
    const auto tree = sim.treeIn(x);
    if (!tree) continue;
    sim.order({sim.now() + 1, 1, Kind::dig, *tree});
    settle(sim);
  }
  REQUIRE(miner(sim).carried.count(Tile::trunk) >= wood);
}

}

TEST_CASE("told to cut a tree and make ladders, they climb out of a pit with them") {
  constexpr std::int32_t deep = 9;
  for (std::uint64_t seed = 1; seed <= 6; ++seed) {
    CAPTURE(seed);
    Sim sim(seed);
    const auto& recipe = *core::recipeFor(Tile::ladder);
    cutFor(sim, recipe.from[0].needs);
    const auto wood = miner(sim).carried.count(Tile::trunk);
    sim.order({sim.now() + 1, 1, Kind::make, {}, Tile::ladder});
    settle(sim);
    CHECK(ladders(sim) == recipe.count);
    CHECK(miner(sim).carried.count(Tile::trunk) == wood - recipe.from[0].needs);
    const auto top = ground(seed, pitLeft).y;
    pit(sim, pitLeft, 1, top, deep);
    line(sim, 1, deep, Tile::bedrock); // so that ladders are the only way
    sim.order({sim.now() + 1, 1, Kind::walk, {pitLeft, top + deep - 1}});
    settle(sim);
    REQUIRE(miner(sim).at == Point{pitLeft, top + deep - 1});
    sim.order({sim.now() + 1, 1, Kind::walk, sim.chestAt()});
    settle(sim);
    CHECK(miner(sim).at == sim.chestAt());
    CHECK(laddersIn(sim, {pitLeft, top}, {1, deep}) > 0);
  }
}

TEST_CASE("without the wood for it they go on to the next job, and what has no recipe is refused") {
  Sim sim(1);
  const auto to = above(ground(1, 5));
  CHECK_FALSE(sim.order({1, 1, Kind::make, {}, Tile::coal}));
  CHECK_FALSE(sim.order({1, 1, Kind::make, {}}));
  CHECK(sim.order({1, 1, Kind::make, {}, Tile::planks}));
  CHECK(sim.order({1, 1, Kind::walk, to}));
  settle(sim);
  CHECK(miner(sim).at == to);
  CHECK(carries(sim) == 0);
}

TEST_CASE("each order to make something does it once, takes a while, and can be stopped with nothing lost") {
  Sim sim(1);
  giveOf(sim, Tile::trunk);
  sim.order({sim.now() + 1, 1, Kind::make, {}, Tile::planks});
  sim.order({sim.now() + 1, 1, Kind::make, {}, Tile::ladder});
  run(sim, core::crafting);
  CHECK(miner(sim).doing == core::Person::Doing::crafting);
  CHECK(miner(sim).carried.count(Tile::planks) == 0);
  run(sim, 1);
  CHECK(miner(sim).carried.count(Tile::planks) == 10);
  CHECK(miner(sim).carried.count(Tile::trunk) == 7);
  sim.order({sim.now() + 5, 1, Kind::stop, {}});
  run(sim, 100);
  CHECK(idle(sim));
  CHECK(ladders(sim) == 0);
  CHECK(miner(sim).carried.count(Tile::trunk) == 7);
}

TEST_CASE("planks can be built with, and aren't used to cross a gap while there's earth") {
  Sim sim(1);
  const Point beside{miner(sim).at.x + 1, miner(sim).at.y};
  giveOf(sim, Tile::planks);
  sim.order({sim.now() + 1, 1, Kind::place, beside, Tile::planks});
  settle(sim);
  CHECK(sim.land().front(beside.x, beside.y) == Tile::planks);
  sim.order({sim.now() + 1, 1, Kind::dig, beside});
  settle(sim);
  CHECK(miner(sim).carried.count(Tile::planks) == 10);

  // Over a pit, which takes less than climbing out of it
  intoPit(sim, 3, 6);
  line(sim, 3, 6, Tile::bedrock);
  giveOf(sim, Tile::earth);
  sim.order({sim.now() + 1, 1, Kind::walk, {pitLeft - 1, ground(1, pitLeft).y - 1}});
  settle(sim);
  const Point across{pitLeft + 3, ground(1, pitLeft).y - 1};
  for (auto x = pitLeft - 1; x <= across.x; ++x) sim.land().set(x, across.y, Tile::air, 2);
  sim.order({sim.now() + 1, 1, Kind::walk, across});
  settle(sim);
  CHECK(miner(sim).at == across);
  CHECK(miner(sim).carried.count(Tile::earth) < 10);
  CHECK(miner(sim).carried.count(Tile::planks) == 10);
}

TEST_CASE("making things carries on from a save at any tick") {
  Sim sim(1);
  giveOf(sim, Tile::trunk);
  sim.order({sim.now() + 1, 1, Kind::make, {}, Tile::ladder});
  sim.order({sim.now() + 1, 1, Kind::make, {}, Tile::planks});
  sim.tick();
  while (!idle(sim) && sim.now() < 500) {
    auto again = Sim::load(sim.save());
    REQUIRE(again.has_value());
    if (again) {
      again->tick();
      sim.tick();
      REQUIRE(again->hash() == sim.hash());
    }
  }
  CHECK(ladders(sim) == 10);
}

namespace {

/** What's in a tile, thing or not */
Tile whatIn(Sim& sim, Point at) {
  const auto* thing = sim.land().thingAt(at.x, at.y);
  return thing != nullptr ? thing->what : sim.land().front(at.x, at.y);
}

void place(Sim& sim, Point at, Tile what) { sim.order({sim.now() + 1, 1, Kind::place, at, what}); }

/** A flat place with a floor of stone, open sky over it, and them standing at the left of it */
Point flat(Sim& sim, std::int32_t wide) {
  const auto at = miner(sim).at;
  for (auto x = at.x; x < at.x + wide; ++x) {
    for (auto y = at.y - 8; y <= at.y; ++y) {
      sim.land().set(x, y, Tile::air, 1);
      sim.land().setBack(x, y, Tile::air, 1);
    }
    sim.land().set(x, at.y + 1, Tile::stone, 1);
  }
  return at;
}

}

TEST_CASE("told what to make and where to put it, they build a house with a door, a bed and a torch") {
  Sim sim(1);
  const auto start = flat(sim, 14);
  const auto left = start.x + 4, floor = start.y;
  const auto right = left + 6, roof = floor - 2;
  const auto make = [&](Tile what) { sim.order({sim.now() + 1, 1, Kind::make, {}, what}); };
  for (int i = 0; i < 2; ++i) giveOf(sim, Tile::trunk);
  giveOf(sim, Tile::coal);
  giveOf(sim, Tile::earth);
  // In an order that leaves a slot for each
  for (const auto what : {Tile::planks, Tile::planks, Tile::door, Tile::bed, Tile::torch, Tile::planks})
    make(what);
  place(sim, {left + 1, floor}, Tile::bed);
  place(sim, {left + 4, floor}, Tile::torch);
  place(sim, {right, floor}, Tile::door);
  place(sim, {left, floor}, Tile::planks);
  place(sim, {left - 1, floor}, Tile::earth); // a step up, to take away after
  place(sim, {left, floor - 1}, Tile::planks);
  // From on top of the wall, or they couldn't get up to the rest of the roof
  sim.order({sim.now() + 1, 1, Kind::walk, {left, roof}});
  for (auto x = left; x <= right; ++x) place(sim, {x, roof}, Tile::planks);
  // Back over the roof, as to dig they'd go straight through the house
  sim.order({sim.now() + 1, 1, Kind::walk, {left - 2, floor}});
  sim.order({sim.now() + 1, 1, Kind::dig, {left - 1, floor}});
  settle(sim);
  sim.order({sim.now() + 1, 0, Kind::join, {right + 2, floor}});
  sim.order({sim.now() + 2, 2, Kind::walk, {left + 2, floor}});
  run(sim, 60);
  CHECK(sim.person(2)->at == Point{left + 2, floor}); // in by the door

  for (auto x = left; x <= right; ++x) CHECK(whatIn(sim, {x, roof}) == Tile::planks);
  for (const auto y : {floor, floor - 1}) {
    CHECK(whatIn(sim, {left, y}) == Tile::planks);
    CHECK(whatIn(sim, {right, y}) == Tile::door);
  }
  for (const auto x : {left + 1, left + 2}) CHECK(whatIn(sim, {x, floor}) == Tile::bed);
  CHECK(whatIn(sim, {left + 4, floor}) == Tile::torch);
  CHECK(whatIn(sim, {left - 1, floor}) == Tile::air);
  CHECK(Sim::load(sim.save()).has_value());
}

TEST_CASE("a thing needs room for all of it and a floor, and a torch only something beside it") {
  Sim sim(1);
  const auto at = flat(sim, 12);
  const auto floor = at.y;
  for (const auto what : {Tile::door, Tile::bed, Tile::torch, Tile::planks}) giveOf(sim, what);
  sim.land().set(at.x + 3, floor - 1, Tile::planks, 1);
  sim.land().set(at.x + 6, floor + 1, Tile::air, 1);
  place(sim, {at.x + 3, floor}, Tile::door); // too low
  place(sim, {at.x + 5, floor}, Tile::bed);  // half over a hole
  place(sim, at, Tile::torch);               // where the chest is
  settle(sim);
  CHECK(carries(sim) == 40);
  place(sim, {at.x + 2, floor - 1}, Tile::torch); // on the side of the planks
  place(sim, {at.x + 1, floor - 1}, Tile::torch); // with nothing there
  settle(sim);
  CHECK(whatIn(sim, {at.x + 2, floor - 1}) == Tile::torch);
  CHECK(whatIn(sim, {at.x + 1, floor - 1}) == Tile::air);
  place(sim, {at.x + 4, floor}, Tile::door);
  place(sim, {at.x + 4, floor - 1}, Tile::planks); // where the top of the door is
  place(sim, {at.x + 4, floor}, Tile::bed);
  settle(sim);
  CHECK(whatIn(sim, {at.x + 4, floor - 1}) == Tile::door);
  CHECK(miner(sim).carried.count(Tile::planks) == 10);
  CHECK(miner(sim).carried.count(Tile::bed) == 10);
}

TEST_CASE("a thing comes down whole when it's dug, or when what it stands on is") {
  Sim sim(1);
  const auto at = flat(sim, 12);
  giveOf(sim, Tile::bed);
  giveOf(sim, Tile::door);
  const auto dig = [&](Point where) {
    sim.order({sim.now() + 1, 1, Kind::dig, where});
    settle(sim);
  };
  place(sim, {at.x + 3, at.y}, Tile::bed);
  place(sim, {at.x + 6, at.y}, Tile::door);
  settle(sim);
  CHECK(carries(sim) == 18);
  dig({at.x + 4, at.y}); // the other end of it
  CHECK(whatIn(sim, {at.x + 3, at.y}) == Tile::air);
  CHECK(miner(sim).carried.count(Tile::bed) == 10);
  CHECK(sim.land().front(at.x + 4, at.y + 1) == Tile::stone);
  dig({at.x + 6, at.y + 1}); // the floor, which leaves nothing for it to stand on
  CHECK(whatIn(sim, {at.x + 6, at.y}) == Tile::air);
  CHECK(whatIn(sim, {at.x + 6, at.y - 1}) == Tile::air);
  CHECK(miner(sim).carried.count(Tile::door) == 10);
}

TEST_CASE("clearing a room leaves the things in it") {
  Sim sim(1);
  const auto at = flat(sim, 12);
  giveOf(sim, Tile::bed);
  place(sim, {at.x + 3, at.y}, Tile::bed);
  sim.order({sim.now() + 1, 1, Kind::clear, {at.x + 1, at.y - 1}, Tile::air, {8, 2}});
  settle(sim);
  CHECK(whatIn(sim, {at.x + 3, at.y}) == Tile::bed);
}

TEST_CASE("a thing across the edge of a chunk is found from both sides, and is still there after a save") {
  core::World land(1);
  land.put({.what = Tile::bed, .x = 31, .y = -200, .by = 1});
  land.put({.what = Tile::door, .x = 40, .y = -192, .by = 1}); // its top is in the chunk above
  CHECK(land.thingAt(30, -200) == nullptr);
  CHECK(land.thingAt(31, -200) != nullptr);
  CHECK(land.thingAt(32, -200) != nullptr);
  CHECK(land.thingAt(33, -200) == nullptr);
  CHECK(land.thingAt(40, -193) != nullptr);
  CHECK(land.thingAt(40, -194) == nullptr);
  CHECK(land.thingAt(40, -191) == nullptr);
  land.take(32, -200);
  CHECK(land.thingAt(31, -200) == nullptr);
  CHECK(land.things(core::World::placeOf(40, -192)).size() == 1);

  Sim sim(1);
  const auto y = miner(sim).at.y - 40;
  sim.land().put({.what = Tile::bed, .x = 31, .y = y, .by = 1});
  auto again = Sim::load(sim.save());
  REQUIRE(again.has_value());
  if (again) {
    CHECK(whatIn(*again, {32, y}) == Tile::bed);
    CHECK(again->hash() == sim.hash());
  }
  sim.land().put({.what = Tile::torch, .x = 32, .y = y, .by = 1}); // in the same place
  CHECK_FALSE(Sim::load(sim.save()).has_value());
}

namespace {

/** Goes on until nobody has anything left to do. Returns how many ticks it took. */
std::uint64_t settleAll(Sim& sim) {
  const auto before = sim.now();
  sim.tick();
  const auto busy = [&] {
    for (std::uint32_t each = 1; sim.person(each) != nullptr; ++each) {
      if (!sim.person(each)->jobs.empty()) return true;
    }
    return false;
  };
  while (busy() && sim.now() < before + 20000) sim.tick();
  CHECK_FALSE(busy());
  return sim.now() - before;
}

/** A build order, and then until there's nothing left to do. Returns how many ticks it took. */
std::uint64_t build(Sim& sim, Point corner, core::Size size, Tile what, std::uint32_t miners = 1,
                    Kind goal = Kind::build) {
  for (std::uint32_t each = 1; each <= miners; ++each)
    CHECK(sim.order({sim.now() + 1, each, goal, corner, what, size}));
  return settleAll(sim);
}

/** Whether what was asked for is a room, all of it and no more */
bool built(Sim& sim, Point corner, core::Size size) {
  const auto room = sim.roomAt(corner);
  return room && room->doors == 1 &&
         room->tiles.size() == static_cast<std::size_t>(size.wide) * static_cast<std::size_t>(size.tall);
}

}

TEST_CASE("a wall goes behind a tile, next to another or something solid, and only where there's none") {
  Sim sim(1);
  const auto [x, floor] = flat(sim, 10);
  giveOf(sim, Tile::planks);
  const auto wall = [&](Point at) { sim.order({sim.now() + 1, 1, Kind::wall, at, Tile::planks}); };
  wall({x + 2, floor - 1}); // with nothing to hold it
  settle(sim);
  CHECK(sim.land().back(x + 2, floor - 1) == Tile::air);
  wall({x + 2, floor});
  wall({x + 2, floor - 1});
  wall({x + 2, floor});
  settle(sim);
  CHECK(sim.land().back(x + 2, floor) == Tile::planks);
  CHECK(sim.land().back(x + 2, floor - 1) == Tile::planks);
  CHECK(sim.land().front(x + 2, floor) == Tile::air); // so it can still be walked through
  CHECK(miner(sim).carried.count(Tile::planks) == 8);
  CHECK_FALSE(sim.order({sim.now() + 1, 1, Kind::wall, {x, floor}, Tile::ladder}));
}

TEST_CASE("it's a room only with walls all around and behind, and a door") {
  Sim sim(1);
  const auto [x, floor] = flat(sim, 12);
  auto& land = sim.land();
  for (auto across = x + 2; across <= x + 6; ++across) land.set(across, floor - 2, Tile::planks, 1);
  for (auto up = 0; up < 2; ++up) {
    land.set(x + 2, floor - up, Tile::planks, 1);
    for (auto across = x + 3; across <= x + 5; ++across) land.setBack(across, floor - up, Tile::planks, 1);
  }
  const Point in{x + 4, floor};
  CHECK_FALSE(sim.roomAt(in)); // open at one end
  land.put({.what = Tile::door, .x = x + 6, .y = floor, .by = 1});
  land.put({.what = Tile::bed, .x = x + 3, .y = floor, .by = 1});
  const auto room = sim.roomAt(in);
  REQUIRE(room);
  if (room) {
    CHECK(room->tiles.size() == 6);
    CHECK(room->doors == 1);
    CHECK(room->beds == 1);
  }
  CHECK_FALSE(sim.roomAt({x + 6, floor}));  // the door
  CHECK_FALSE(sim.roomAt({x + 8, floor}));  // outside
  CHECK_FALSE(sim.roomAt({x + 2, floor}));  // a wall
  land.set(x + 4, floor - 2, Tile::air, 1); // a hole in the roof
  CHECK_FALSE(sim.roomAt(in));
  land.set(x + 4, floor - 2, Tile::planks, 1);
  CHECK(sim.roomAt(in));
  land.take(x + 6, floor);
  land.set(x + 6, floor, Tile::planks, 1);
  land.set(x + 6, floor - 1, Tile::planks, 1);
  CHECK_FALSE(sim.roomAt(in)); // no way in
}

TEST_CASE(
    "told only to build a room, with nothing on them, they get the wood and build it, whatever the land") {
  for (std::uint64_t seed = 1; seed <= 8; ++seed) {
    for (const core::Size size : {core::Size{5, 2}, core::Size{4, 3}, core::Size{7, 4}}) {
      CAPTURE(seed);
      CAPTURE(size.wide);
      Sim sim(seed);
      const Point corner{12, core::surface(seed, 12) - size.tall};
      build(sim, corner, size, Tile::planks);
      CHECK(built(sim, corner, size));
    }
  }
}

TEST_CASE("a room is built deep in the ground, and in a cave") {
  for (std::uint64_t seed = 1; seed <= 8; ++seed) {
    CAPTURE(seed);
    Sim sim(seed);
    const Point corner{8, core::surface(seed, 8) + 15};
    build(sim, corner, {6, 3}, Tile::planks);
    CHECK(built(sim, corner, {6, 3}));
  }
}

TEST_CASE("several build the same room, and sooner than one alone") {
  std::uint64_t alone = 0, together = 0;
  for (std::uint64_t seed = 1; seed <= 6; ++seed) {
    CAPTURE(seed);
    const Point corner{12, core::surface(seed, 12) - 3};
    for (const auto miners : {1U, 4U}) {
      CAPTURE(miners);
      Sim sim(seed);
      for (auto each = 1U; each < miners; ++each) sim.order({1, 0, Kind::join, sim.chestAt()});
      sim.tick();
      (miners == 1 ? alone : together) += build(sim, corner, {10, 3}, Tile::planks, miners);
      CHECK(built(sim, corner, {10, 3}));
    }
  }
  MESSAGE("ticks alone ", alone / 6, ", with four ", together / 6);
  CHECK(together < alone);
}

TEST_CASE("a room far larger than most is built too") {
  Sim sim(1);
  for (auto each = 1; each < 4; ++each) sim.order({1, 0, Kind::join, sim.chestAt()});
  sim.tick();
  const core::Size size{64, 8};
  const Point corner{12, core::surface(1, 12) - size.tall};
  build(sim, corner, size, Tile::planks, 4);
  CHECK(built(sim, corner, size));
}

TEST_CASE("a preview says why an order would come to nothing, and changes nothing") {
  using core::Refusal;
  Sim sim(1);
  sim.tick();
  const auto chest = sim.chestAt();
  const Point corner{12, core::surface(1, 12) - 2};
  const auto before = sim.hash();
  const auto why = [&](std::uint32_t who, Kind kind, Point at, Tile what = Tile::planks,
                       core::Size size = {5, 2}) {
    return sim.preview({sim.now() + 1, who, kind, at, what, size}).why;
  };
  CHECK(why(1, Kind::home, corner) == Refusal::none);
  CHECK(why(1, Kind::home, corner, Tile::planks, {64, 64}) == Refusal::none);
  CHECK(why(1, Kind::home, corner, Tile::planks, {65, 2}) == Refusal::large);
  CHECK(why(1, Kind::home, corner, Tile::planks, {1, 2}) == Refusal::small);
  CHECK(why(1, Kind::build, corner, Tile::ladder) == Refusal::material);
  CHECK(why(1, Kind::build, {chest.x - 5, chest.y}) == Refusal::chest); // in the wall
  CHECK(why(1, Kind::build, {chest.x + 2, chest.y}) == Refusal::none);  // right beside it
  CHECK(why(1, Kind::clear, chest) == Refusal::none);
  CHECK(why(1, Kind::clear, {0, INT32_MIN}) == Refusal::far);
  CHECK(why(0, Kind::join, {12, core::surface(1, 12) + 1}) == Refusal::solid);
  CHECK(why(2, Kind::stop, {}) == Refusal::person);
  CHECK(sim.preview({sim.now(), 1, Kind::stop, {}}).why == Refusal::late);
  CHECK(sim.hash() == before);
  sim.order({sim.now() + 1, 0, Kind::join, chest});
  CHECK(why(2, Kind::stop, {}) == Refusal::none); // as they'll be there by then
  CHECK(why(3, Kind::stop, {}) == Refusal::person);
}

TEST_CASE("a preview has the door where it goes") {
  bool left = false, right = false;
  for (std::uint64_t seed = 1; seed <= 8; ++seed) {
    CAPTURE(seed);
    Sim sim(seed);
    sim.tick();
    const Point corner{12, core::surface(seed, 12) - 2};
    const auto door = sim.preview({sim.now() + 1, 1, Kind::build, corner, Tile::planks, {5, 2}}).door;
    REQUIRE(door);
    if (!door) continue;
    (door->x < corner.x ? left : right) = true;
    build(sim, corner, {5, 2}, Tile::planks);
    const auto* there = sim.land().thingAt(door->x, door->y);
    CHECK((there != nullptr && there->what == Tile::door));
  }
  MESSAGE("doors to the left ", left, ", to the right ", right);
}

TEST_CASE("a hole made in a room while it's being built is mended") {
  Sim sim(1);
  const auto at = flat(sim, 14);
  const Point corner{at.x + 4, at.y - 1};
  const Point wall{corner.x + 5, corner.y}; // on the side away from the door
  sim.order({sim.now() + 1, 1, Kind::build, corner, Tile::planks, {5, 2}});
  while (sim.land().front(wall.x, wall.y) != Tile::planks && sim.now() < 20000) sim.tick();
  REQUIRE_FALSE(idle(sim));
  sim.land().set(wall.x, wall.y, Tile::air, 1);
  settle(sim);
  CHECK(sim.land().front(wall.x, wall.y) == Tile::planks);
  CHECK(built(sim, corner, {5, 2}));
}

TEST_CASE("a room of no use is refused, and one over the chest does nothing") {
  Sim sim(1);
  const auto at = flat(sim, 14);
  const Point corner{at.x + 4, at.y - 1};
  CHECK_FALSE(sim.order({sim.now() + 1, 1, Kind::build, corner, Tile::ladder, {5, 2}}));
  CHECK_FALSE(sim.order({sim.now() + 1, 1, Kind::build, corner, Tile::planks, {5, 1}})); // too low for a door
  CHECK_FALSE(sim.order({sim.now() + 1, 1, Kind::build, corner, Tile::planks, {65, 2}}));
  sim.order({sim.now() + 1, 1, Kind::build, at, Tile::planks, {5, 2}}); // over the chest
  settle(sim);
  CHECK_FALSE(sim.roomAt(at));
}

namespace {

/** Whether it's a room with one bed and one torch in it */
bool furnished(Sim& sim, Point corner, core::Size size) {
  const auto room = sim.roomAt(corner);
  return built(sim, corner, size) && room && room->beds == 1 && room->torches == 1;
}

/** Puts coal in the chest, so that nobody has to wait for it, and has others join the first */
void prepare(Sim& sim, std::uint32_t miners) {
  giveOf(sim, Tile::coal);
  sim.order({sim.now() + 1, 1, Kind::unload, {}});
  for (auto each = 1U; each < miners; ++each) sim.order({sim.now() + 1, 0, Kind::join, sim.chestAt()});
  settle(sim);
}

}

TEST_CASE("told only to make a home, they build the room and then put a bed and a torch in it") {
  for (std::uint64_t seed = 1; seed <= 6; ++seed) {
    for (const auto miners : {1U, 4U}) {
      for (const core::Size size : {core::Size{2, 2}, core::Size{6, 3}}) {
        CAPTURE(seed);
        CAPTURE(miners);
        CAPTURE(size.wide);
        Sim sim(seed);
        prepare(sim, miners);
        const Point corner{12, core::surface(seed, 12) - size.tall};
        build(sim, corner, size, Tile::planks, miners, Kind::home);
        CHECK(furnished(sim, corner, size));
      }
    }
  }
}

TEST_CASE("a crew told of three homes makes them all, and leaves them whole on the way to the next") {
  for (std::uint64_t seed = 1; seed <= 4; ++seed) {
    CAPTURE(seed);
    Sim sim(seed);
    prepare(sim, 6);
    const core::Size size{5, 2};
    std::vector<Point> corners;
    for (const auto x : {-20, 12, 26}) corners.push_back({x, core::surface(seed, x) - size.tall});
    for (const auto corner : corners) {
      for (auto each = 1U; each <= 6; ++each)
        sim.order({sim.now() + 1, each, Kind::home, corner, Tile::planks, size});
    }
    settleAll(sim);
    for (const auto corner : corners) CHECK(furnished(sim, corner, size));
    CHECK(sim.finished().size() == 3); // each only once
  }
}

TEST_CASE(
    "someone in a home that's done leaves by its door to dig on the other side, until that's taken down") {
  Sim sim(1);
  prepare(sim, 2);
  const core::Size size{5, 2};
  const Point corner{12, core::surface(1, 12) + 10};
  build(sim, corner, size, Tile::planks, 1, Kind::home);
  REQUIRE(furnished(sim, corner, size));
  REQUIRE(sim.finished().size() == 1);
  const auto door = sim.finished().front().openings.front().at;
  const auto side = door.x < corner.x ? corner.x + size.wide : corner.x - 1; // the wall away from it
  const Point beyond{door.x < corner.x ? side + 6 : side - 6, corner.y + 1};
  const Point in{corner.x + 2, corner.y + 1};
  for (const auto each : {1U, 2U}) { // whoever made it or not
    CAPTURE(each);
    sim.order({sim.now() + 1, each, Kind::walk, in});
    sim.order({sim.now() + 1, each, Kind::dig, {beyond.x, beyond.y + static_cast<std::int32_t>(each)}});
    settleAll(sim);
    CHECK(furnished(sim, corner, size));
  }
  auto again = Sim::load(sim.save());
  REQUIRE(again.has_value());
  if (again) CHECK(again->finished().size() == 1);
  sim.order({sim.now() + 1, 1, Kind::dig, door});
  settleAll(sim);
  CHECK(sim.finished().empty());
}

TEST_CASE("nobody gathers from the ground around a home that's done") {
  Sim sim(1);
  prepare(sim, 1);
  const core::Size size{5, 2};
  const Point corner{12, core::surface(1, 12) + 1};
  build(sim, corner, size, Tile::planks, 1, Kind::home);
  REQUIRE(furnished(sim, corner, size));
  for (int i = 0; i < 4; ++i) {
    sim.order({sim.now() + 1, 1, Kind::walk, {corner.x + 2, corner.y + 1}});
    sim.order({sim.now() + 1, 1, Kind::gather, {}, Tile::earth});
  }
  settleAll(sim);
  CHECK(sim.chest().count(Tile::earth) >= 40);
  CHECK(furnished(sim, corner, size));
}

TEST_CASE("a home with a bed already in it only gets what's missing, and one that's done takes no time") {
  Sim sim(1);
  prepare(sim, 1);
  const Point corner{12, core::surface(1, 12) - 2};
  build(sim, corner, {5, 2}, Tile::planks);
  sim.land().put({.what = Tile::bed, .x = corner.x + 1, .y = corner.y + 1, .by = 1});
  build(sim, corner, {5, 2}, Tile::planks, 1, Kind::home);
  CHECK(furnished(sim, corner, {5, 2}));
  CHECK(build(sim, corner, {5, 2}, Tile::planks, 1, Kind::home) == 1);
}

namespace {

/** Cuts every tree from one column to another, and leaves nothing to grow */
void fellAll(Sim& sim, std::int32_t from, std::int32_t to) {
  for (auto x = from; x <= to; ++x) {
    for (auto y = ground(1, x).y - 1; sim.land().front(x, y) == Tile::trunk; --y)
      sim.land().set(x, y, Tile::air, 2);
  }
}

}

TEST_CASE("with no tree in sight they walk until they see one, and build with that") {
  const core::Size size{5, 2};
  const Point corner{12, core::surface(1, 12) - size.tall};
  Sim sim(1);
  fellAll(sim, -400, 400);
  prepare(sim, 1);
  sim.order({sim.now() + 1, 1, Kind::home, corner, Tile::planks, size});
  std::int32_t furthest = 0;
  for (int i = 0; i < 400 && (i == 0 || !idle(sim)); ++i) {
    run(sim, 50);
    furthest = std::max(furthest, std::abs(miner(sim).at.x));
    auto again = Sim::load(sim.save()); // on the way there too
    REQUIRE(again.has_value());
    if (again) sim = std::move(*again);
  }
  CHECK(furthest > 400);
  CHECK(miner(sim).gaveUp.tick == 0);
  CHECK(furnished(sim, corner, size));
}

TEST_CASE("told to gather wood with no tree in sight, they walk until they see one") {
  Sim sim(1);
  fellAll(sim, -300, 300);
  sim.order({1, 1, Kind::gather, {}, Tile::trunk});
  settle(sim);
  CHECK(sim.chest().count(Tile::trunk) >= 10);
}

TEST_CASE(
    "at the edge of the world with no trees a home is given up on, and one too small for a bed is refused") {
  Sim sim(1);
  const auto edge = core::World::reach - 1;
  fellAll(sim, edge - 300, edge);
  const auto x = edge - 40;
  const Point corner{x, core::surface(1, x) - 2};
  sim.order({1, 0, Kind::join, {x - 4, core::surface(1, x - 4) - 1}});
  sim.tick();
  sim.order({2, 2, Kind::home, corner, Tile::planks, {5, 2}});
  settleAll(sim);
  CHECK(sim.person(2)->gaveUp.tick > 0);
  CHECK(sim.person(2)->gaveUp.at == corner);
  CHECK(sim.person(2)->gaveUp.lacks == Tile::trunk);
  CHECK_FALSE(sim.order({sim.now() + 1, 1, Kind::home, corner, Tile::planks, {1, 2}}));
}

TEST_CASE("a home is left with no ladders in it, and none around it but on the only way out") {
  constexpr core::Size size{5, 5};
  int around = 0;
  for (std::uint64_t seed = 1; seed <= 12; ++seed) {
    CAPTURE(seed);
    Sim sim(seed);
    prepare(sim, 1);
    const Point corner{12, core::surface(seed, 12) - size.tall};
    build(sim, corner, size, Tile::planks, 1, Kind::home);
    CHECK(furnished(sim, corner, size));
    CHECK(laddersIn(sim, corner, size) == 0);
    around += laddersIn(sim, {corner.x - 4, corner.y - 4}, {size.wide + 8, size.tall + 8});
  }
  MESSAGE("ladders left around 12 homes: ", around);
  CHECK(around <= 24);
}

TEST_CASE("they go through the floor of what they're building when it covers the chest, and mend it") {
  Sim sim(1);
  prepare(sim, 1);
  const core::Size size{20, 5};
  const Point corner{sim.chestAt().x - 10, sim.chestAt().y - size.tall - 1};
  build(sim, corner, size, Tile::planks, 1, Kind::home);
  CHECK(furnished(sim, corner, size));
}

namespace {

/** Whether it's a house of two rooms with a hatch between them, a door into the lower, a bed in the upper and
 * a torch in both, and a ladder up to the hatch that's the only one in it */
bool housed(Sim& sim, Point corner, core::Size size) {
  const auto lowerTall = size.tall / 2;
  const auto upper = sim.roomAt(corner), lower = sim.roomAt({corner.x + 1, corner.y + size.tall - 1});
  if (!upper || !lower) return false;
  const auto tiles = [&](std::int32_t tall) {
    return static_cast<std::size_t>(size.wide) * static_cast<std::size_t>(tall);
  };
  return lower->tiles.size() == tiles(lowerTall) && upper->tiles.size() == tiles(size.tall - 1 - lowerTall) &&
         lower->doors == 1 && lower->hatches == 1 && upper->doors == 0 && upper->hatches == 1 &&
         upper->beds == 1 && upper->torches == 1 && lower->torches == 1 &&
         laddersIn(sim, corner, size) == lowerTall;
}

}

TEST_CASE("someone building keeps their wood and planks when they unload, until it's done") {
  Sim sim(1);
  prepare(sim, 1);
  for (const auto what : {Tile::trunk, Tile::planks, Tile::stone, Tile::granite, Tile::copper, Tile::iron,
                          Tile::earth, Tile::coal})
    giveOf(sim, what);
  const core::Size size{5, 5};
  const Point corner{12, core::surface(1, 12) - size.tall};
  sim.order({sim.now() + 1, 1, Kind::house, corner, Tile::earth, size});
  bool unloaded = false;
  for (int i = 0; i < 20000 && (i == 0 || !idle(sim)); ++i) {
    const auto wood = miner(sim).carried.count(Tile::trunk), planks = miner(sim).carried.count(Tile::planks);
    const auto coal = miner(sim).carried.count(Tile::coal);
    sim.tick();
    if (unloaded || coal == 0 || miner(sim).carried.has(Tile::coal)) continue;
    unloaded = true;
    CHECK(wood > 0);
    CHECK(miner(sim).carried.count(Tile::trunk) >= wood);
    CHECK(miner(sim).carried.count(Tile::planks) == std::min(planks, core::mostInSlot));
  }
  CHECK(unloaded);
  CHECK(housed(sim, corner, size));
  sim.order({sim.now() + 1, 1, Kind::unload, {}});
  settle(sim);
  CHECK(carries(sim) == 0);
}

TEST_CASE("told only to make a house, they build two floors with a hatch and a ladder that stays") {
  for (std::uint64_t seed = 1; seed <= 6; ++seed) {
    for (const auto miners : {1U, 3U}) {
      for (const core::Size size : {core::Size{3, 5}, core::Size{6, 7}}) {
        CAPTURE(seed);
        CAPTURE(miners);
        CAPTURE(size.wide);
        Sim sim(seed);
        prepare(sim, miners);
        const Point corner{12, core::surface(seed, 12) - size.tall};
        build(sim, corner, size, Tile::planks, miners, Kind::house);
        CHECK(housed(sim, corner, size));
      }
    }
  }
}

TEST_CASE("a house is made deep down too, and anyone can walk up to the bed and out again") {
  const core::Size size{6, 5};
  for (std::uint64_t seed = 1; seed <= 6; ++seed) {
    CAPTURE(seed);
    Sim sim(seed);
    prepare(sim, 1);
    const Point corner{8, core::surface(seed, 8) + 12};
    build(sim, corner, size, Tile::planks, 1, Kind::house);
    CHECK(housed(sim, corner, size));
    const Point upstairs{corner.x + 2, corner.y + 1}, downstairs{corner.x + 2, corner.y + size.tall - 1};
    for (const auto at : {downstairs, upstairs, downstairs}) {
      sim.order({sim.now() + 1, 1, Kind::walk, at});
      for (int i = 0; i < 10000 && miner(sim).at != at; ++i) sim.tick();
      CHECK(miner(sim).at == at);
      settle(sim); // which may be to go to bed after
    }
    CHECK(housed(sim, corner, size)); // so they broke nothing
  }
}

TEST_CASE("a house that lost its hatch or its ladder gets them back, and one that's done takes no time") {
  Sim sim(1);
  prepare(sim, 1);
  const core::Size size{5, 5};
  const Point corner{12, core::surface(1, 12) - size.tall};
  const auto hatch = sim.preview({sim.now() + 1, 1, Kind::house, corner, Tile::planks, size}).hatch;
  REQUIRE(hatch);
  if (!hatch) return;
  build(sim, corner, size, Tile::planks, 1, Kind::house);
  CHECK(sim.land().front(hatch->x, hatch->y) == Tile::hatch);
  CHECK(build(sim, corner, size, Tile::planks, 1, Kind::house) == 1);
  sim.land().set(hatch->x, hatch->y, Tile::planks, 1);
  sim.land().set(hatch->x, hatch->y + 1, Tile::air, 1);
  build(sim, corner, size, Tile::planks, 1, Kind::house);
  CHECK(housed(sim, corner, size));
}

TEST_CASE("a house needs room for two floors, a door, and a bed beside the hatch") {
  Sim sim(1);
  const Point corner{12, core::surface(1, 12) - 5};
  const auto takes = [&](core::Size size) {
    return sim.order({sim.now() + 1, 1, Kind::house, corner, Tile::planks, size});
  };
  CHECK_FALSE(takes({2, 5}));
  CHECK_FALSE(takes({3, 4}));
  CHECK(takes({3, 5}));
}

TEST_CASE("making a house carries on from a save at any tick") {
  Sim sim(2);
  prepare(sim, 2);
  const core::Size size{4, 5};
  const Point corner{12, core::surface(2, 12) - size.tall};
  for (const auto each : {1U, 2U}) sim.order({sim.now() + 1, each, Kind::house, corner, Tile::planks, size});
  sim.tick();
  while (!idle(sim) && sim.now() < 5000) {
    auto again = Sim::load(sim.save());
    REQUIRE(again.has_value());
    if (again) {
      again->tick();
      sim.tick();
      REQUIRE(again->hash() == sim.hash());
    }
  }
  settleAll(sim);
  CHECK(housed(sim, corner, size));
}

TEST_CASE("someone fetches from the chest what's there, as much as fits in a slot") {
  Sim sim(1);
  giveOf(sim, Tile::coal);
  sim.order({sim.now() + 1, 1, Kind::unload, {}});
  settle(sim);
  sim.order({sim.now() + 1, 1, Kind::walk, above(ground(1, 5))});
  sim.order({sim.now() + 1, 1, Kind::fetch, {}, Tile::iron}); // there's none
  sim.order({sim.now() + 1, 1, Kind::fetch, {}, Tile::coal});
  settle(sim);
  CHECK(miner(sim).carried.count(Tile::coal) == 10);
  CHECK(sim.chest().total() == 0);
}

TEST_CASE("building carries on from a save at any tick") {
  Sim sim(2);
  prepare(sim, 1);
  const Point corner{12, core::surface(2, 12) - 3};
  sim.order({sim.now() + 1, 0, Kind::join, sim.chestAt()});
  for (const auto each : {1U, 2U}) sim.order({sim.now() + 2, each, Kind::home, corner, Tile::planks, {4, 3}});
  run(sim, 2);
  while (!idle(sim) && sim.now() < 5000) {
    auto again = Sim::load(sim.save());
    REQUIRE(again.has_value());
    if (again) {
      again->tick();
      sim.tick();
      REQUIRE(again->hash() == sim.hash());
    }
  }
  settleAll(sim);
  CHECK(furnished(sim, corner, {4, 3}));
}

namespace {

/** Until they're done, however far they have to go */
void settleLong(Sim& sim) {
  sim.tick();
  for (int i = 0; i < 200000 && !idle(sim); ++i) sim.tick();
  REQUIRE(idle(sim));
}

}

TEST_CASE("told only what to gather, they find some, dig it and bring a slotful to the chest") {
  for (const auto what : {Tile::earth, Tile::stone, Tile::coal, Tile::trunk}) {
    for (std::uint64_t seed = 1; seed <= 12; ++seed) {
      CAPTURE(core::kind(what).name);
      CAPTURE(seed);
      Sim sim(seed);
      sim.order({1, 1, Kind::gather, {}, what});
      settleLong(sim);
      CHECK(sim.chest().count(what) >= 10);
      CHECK(carries(sim) < 10); // only what they've dug since, on the way to something to eat
    }
  }
}

TEST_CASE("from deep down they go up for earth, and what's never in the ground is refused") {
  Sim sim(1);
  const Point deep{4, miner(sim).at.y + 150};
  sim.order({1, 1, Kind::dig, deep});
  sim.order({1, 1, Kind::unload, {}});
  settleLong(sim); // with no ladders they climb the whole way
  const auto before = sim.chest().count(Tile::earth);
  sim.order({sim.now() + 1, 1, Kind::dig, {deep.x, deep.y + 1}});
  sim.order({sim.now() + 1, 1, Kind::gather, {}, Tile::earth});
  settleLong(sim);
  CHECK(sim.chest().count(Tile::earth) >= before + 10);
  for (const auto what : {Tile::planks, Tile::ladder, Tile::leaves, Tile::sapling, Tile::bedrock, Tile::bed})
    CHECK(sim.preview({sim.now() + 1, 1, Kind::gather, {}, what}).why == core::Refusal::material);
}

TEST_CASE("nobody gathers what someone placed, what the chest stands on, or what holds something up") {
  Sim sim(1);
  const auto chest = sim.chestAt();
  std::vector<Point> placed;
  for (auto x = chest.x + 4; x <= chest.x + 9; ++x) {
    const Point at{x, core::surface(1, x) - 1};
    if (sim.land().front(at.x, at.y) == Tile::trunk) continue;
    sim.land().set(at.x, at.y, Tile::earth, 2);
    placed.push_back(at);
  }
  const Point torch{chest.x - 7, core::surface(1, chest.x - 7) - 1};
  sim.land().put({.what = Tile::torch, .x = torch.x, .y = torch.y, .by = 2});
  for (int i = 0; i < 3; ++i) sim.order({1, 1, Kind::gather, {}, Tile::earth});
  settleLong(sim);
  CHECK(sim.chest().count(Tile::earth) >= 30);
  for (const auto at : placed) CHECK(sim.land().front(at.x, at.y) == Tile::earth);
  CHECK(sim.land().thingAt(torch.x, torch.y) != nullptr);
  CHECK(core::blocked(sim.land(), {chest.x, chest.y + 1}));
}

TEST_CASE("several gather at once, each their own slotful") {
  Sim sim(3);
  for (int i = 0; i < 4; ++i) sim.order({1, 0, Kind::join, sim.chestAt()});
  for (const auto each : {1U, 2U, 3U, 4U, 5U}) sim.order({2, each, Kind::gather, {}, Tile::coal});
  run(sim, 30000);
  waken(sim);
  for (const auto each : {1U, 2U, 3U, 4U, 5U}) CHECK(sim.person(each)->jobs.empty());
  CHECK(sim.chest().count(Tile::coal) >= 50);
}

TEST_CASE("when two dig the same tile, whoever is done first gets it, and the other finds another") {
  Sim sim(3);
  for (int i = 0; i < 4; ++i) sim.order({1, 0, Kind::join, sim.chestAt()});
  for (const auto each : {1U, 2U, 3U, 4U, 5U}) sim.order({2, each, Kind::gather, {}, Tile::earth});
  bool same = false;
  for (int i = 0; i < 10000; ++i) {
    sim.tick();
    for (std::uint32_t one = 1; one <= 5; ++one) {
      for (std::uint32_t other = one + 1; other <= 5; ++other) {
        const auto &a = *sim.person(one), &b = *sim.person(other);
        same |= a.doing == core::Person::Doing::digging && b.doing == a.doing && a.to == b.to;
      }
    }
  }
  waken(sim);
  CHECK(same); // or this shows nothing
  for (const auto each : {1U, 2U, 3U, 4U, 5U}) CHECK(sim.person(each)->jobs.empty());
  CHECK(sim.chest().count(Tile::earth) >= 50);
}

TEST_CASE("gathering carries on from a save at any tick") {
  Sim sim(7);
  sim.order({1, 1, Kind::gather, {}, Tile::stone});
  run(sim, 1);
  while (!idle(sim) && sim.now() < 5000) {
    auto again = Sim::load(sim.save());
    REQUIRE(again.has_value());
    if (again) {
      again->tick();
      sim.tick();
      REQUIRE(again->hash() == sim.hash());
    }
  }
  CHECK(idle(sim));
}

TEST_CASE("alone they make a home of earth, which is done without a torch when there's no coal for one") {
  for (std::uint64_t seed = 1; seed <= 6; ++seed) {
    for (const auto goal : {Kind::home, Kind::house}) {
      CAPTURE(seed);
      CAPTURE(goal);
      Sim sim(seed);
      const core::Size size{5, 5};
      const Point corner{-9, core::surface(seed, -9) - size.tall};
      build(sim, corner, size, Tile::earth, 1, goal);
      CHECK(sim.finished().size() == (goal == Kind::house ? 2 : 1)); // a goal for each floor
      CHECK(sim.land().all(Tile::bed).size() == 1);
      CHECK(sim.land().all(Tile::torch).empty());
      CHECK(miner(sim).gaveUp.tick == 0);
      if (goal == Kind::home) CHECK(built(sim, corner, size));
      CHECK(miner(sim).carried.tool() == core::Tool::hands);
    }
  }
}

TEST_CASE("miners digging for themselves bring the stone for a room, and then go back to their digging") {
  Sim sim(2);
  for (int i = 0; i < 3; ++i) sim.order({1, 0, Kind::join, sim.chestAt()});
  const Point corner{12, core::surface(2, 12) - 2};
  sim.order({2, 1, Kind::build, corner, Tile::stone, {5, 2}});
  for (const auto each : {2U, 3U, 4U}) {
    const auto left = -40 + 12 * static_cast<std::int32_t>(each);
    sim.order({2, each, Kind::clear, {left, core::surface(2, left) + 12}, Tile::air, {10, 28}});
  }
  bool waited = false, tookOn = false;
  for (int i = 0; i < 40000; ++i) {
    sim.tick();
    waited |= !miner(sim).jobs.empty() && miner(sim).jobs.front().kind == core::Job::Kind::fetch;
    for (const auto each : {2U, 3U, 4U}) {
      tookOn |= std::ranges::any_of(sim.person(each)->jobs, [](const core::Job& job) {
        return job.finds() && job.part == core::Job::Part::need;
      });
    }
    if (i % 997 == 0) {
      auto again = Sim::load(sim.save());
      REQUIRE(again.has_value());
      if (again) CHECK(again->hash() == sim.hash());
    }
  }
  CHECK(waited);
  CHECK(tookOn);
  waken(sim);
  CHECK(built(sim, corner, {5, 2}));
  for (const auto each : {1U, 2U, 3U, 4U}) CHECK(sim.person(each)->jobs.empty());
}
