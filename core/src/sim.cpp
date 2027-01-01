#include "sim.hpp"

#include "crops.hpp"
#include "fields.hpp"
#include "generate.hpp"
#include "goals.hpp"
#include "hash.hpp"
#include "light.hpp"
#include "trees.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iterator>
#include <ranges>
#include <tuple>
#include <utility>

namespace core {

namespace {

// Looks without getting closer, before giving up on making a way. Around the chest everyone digs through
// everyone else's ways, and getting home matters more than any one tile.
constexpr std::uint32_t patience = 6;
constexpr std::uint32_t wandering = 2; // and before they stop trying ways around, which can go back and forth
constexpr std::uint32_t patienceHome = 30;
constexpr std::uint32_t mending = 200;     // ticks they'd rather spend than dig through a room
constexpr std::uint32_t mendingEvery = 64; // steps closer, before they look for a way to mend again
constexpr std::uint32_t politeness = 2 * ticksPerSecond;         // ticks to wait for someone in the way
constexpr std::uint32_t enoughWood = 3 * woodInTool;             // to come back with
constexpr std::uint32_t woodForBench = woodInBench + woodInTool; // and a pickaxe to make at it
constexpr std::int32_t doorstep = 2; // columns past the inside of a house: the wall, and a step outside it
constexpr std::int32_t footing = 3;  // rows under its floor that are left alone, with the floor
constexpr std::int32_t byChest = 3;  // tiles around it that nobody gathers, or it would end up in a pit
constexpr std::uint32_t fewestToGather = 5; // even for the last one, as they may build with some on the way
constexpr std::uint32_t emptyTrips = 20;    // to the chest, before they stop looking for something
constexpr std::int32_t lookAgain = 32;      // columns to walk with none in sight, before they look again
constexpr std::int32_t arrived = 4;         // steps from where they were going to look
constexpr std::int32_t groundMoves = 8;     // rows up or down, to look for one in
constexpr std::int32_t plantingReach = 6;   // columns from the tree they cut
constexpr std::uint32_t fruitToTake = 2;    // from the chest, to plant when going for wood
constexpr std::int32_t highestOver = 64;    // rows over what fell, to look for the tree it's from
constexpr std::int32_t highestFill = 3;    // rows over the ground as it was made, to place a tile in the open
constexpr std::uint32_t torchesToTake = 4; // from the chest, to work by
constexpr std::uint32_t growAgain = 30 * ticksPerSecond;    // ticks until what was planted tries again
constexpr std::uint32_t betweenWood = 120 * ticksPerSecond; // ticks between trips for it
constexpr std::uint32_t tryAgain = 5 * 60 * ticksPerSecond; // ticks before anyone goes back to a failed goal
constexpr std::uint32_t remembering = 60 * ticksPerSecond;  // ticks between clearing out land nobody is near

/** What they carry that can be stood on */
std::uint32_t tilesToPlace(const Person& person) {
  std::uint32_t sum = 0;
  for (const auto& stack : person.carried.stacks()) sum += kind(stack.what).solid ? stack.count : 0;
  return sum;
}

}

Tile leastMissed(const Person& person) {
  auto least = Tile::air;
  for (const auto& stack : person.carried.stacks()) {
    if (!kind(stack.what).solid) continue;
    const auto rank = [](Tile tile) {
      return std::tuple(recipeFor(tile) != nullptr, kind(tile).digging, tile);
    };
    if (least == Tile::air || rank(stack.what) < rank(least)) least = stack.what;
  }
  return least;
}

void startOver(Person& person) {
  person.path.clear();
  person.making = false;
  person.closest = UINT32_MAX;
  person.tries = 0;
  person.waited = 0;
}

bool placesFrom(World& world, Point from, Point target, Tile what) {
  if (!stands(world, from)) return false;
  if (from != target) return reaches(world, from, target);
  return !kind(what).solid || !blocked(world, {from.x, from.y - 1});
}

namespace {

/** Whether someone standing here is in the right spot to fill a hole in the floor. They do it from above, or
 * in the hole itself, and come up with it, so that they don't end up under the floor. */
bool floorsFrom(World& world, Point from, Point hole) {
  return from == hole || (from.y < hole.y && reaches(world, from, hole));
}

/** Done with their first job, or it can't be done */
void drop(Person& person) {
  // What they were to take back is always a tile to dig
  if (person.jobs.front().kind == Job::Kind::dig) person.tidying = false;
  person.jobs.pop_front();
  startOver(person);
}

}

bool Job::clears(Point tile) const {
  return kind == Kind::clear && tile.x >= corner.x && tile.x < corner.x + size.wide && tile.y >= corner.y &&
         tile.y < corner.y + size.tall;
}

bool Job::floored(Point tile) const {
  const auto last = corner.y + size.tall - 1;
  return at.y == last && tile.y == last + 1 && clears({tile.x, last}) &&
         (rightwards() ? tile.x < at.x : tile.x > at.x);
}

bool Job::advance() {
  if (kind != Kind::clear) return false;
  const Point along{rightwards() ? at.x + 1 : at.x - 1, at.y};
  const Point down{at.x, at.y + 1};
  const auto next = clears(along) ? along : down;
  if (!clears(next)) return false;
  at = next;
  return true;
}

void putOff(std::deque<Job>& jobs, Job need, Point here) {
  if (jobs.front().part == Job::Part::back) jobs.pop_front();
  jobs.push_front({.kind = Job::Kind::walk, .at = here, .part = Job::Part::back});
  need.part = Job::Part::need;
  jobs.push_front(need);
}

void giveUpNeed(std::deque<Job>& jobs) {
  while (jobs.front().part == Job::Part::need) {
    jobs.pop_front();
    jobs.pop_front(); // its way back
  }
  jobs.pop_front();
}

void giveUpGoal(std::deque<Job>& jobs) {
  while (jobs.front().part == Job::Part::step) jobs.pop_front();
  jobs.front().finish();
}

bool inOrder(const std::deque<Job>& jobs) {
  auto before = Job::Part::work;
  for (const auto& job : jobs) {
    // One way back can't follow another, as what was put off is between them
    if (before == Job::Part::step && job.part != Job::Part::step && job.part != Job::Part::work) return false;
    if (before == Job::Part::need ? job.part != Job::Part::back
                                  : before == Job::Part::back && job.part == Job::Part::back)
      return false;
    before = job.part;
  }
  return before == Job::Part::work;
}

Sim::Sim(std::uint64_t seed) : world(seed), home{0, surface(seed, 0) - 1} {
  Person first;
  first.at = first.to = home;
  first.levels = arriving(1);
  presence.enter(1, first.at);
  people.push_back(std::move(first));
}

Refusal Sim::refusal(const Order& order) const {
  const auto which = static_cast<std::size_t>(order.kind);
  if (order.tick <= ticks) return Refusal::late;
  if (which >= orderKinds.size()) return Refusal::unknown;
  if (static_cast<std::size_t>(order.material) >= kinds.size()) return Refusal::material;
  // Nobody carries a young plant, as it's a fruit or grain until it's planted
  if (orderKinds.at(which).material && (order.material == Tile::air || isYoung(order.material)))
    return Refusal::material;
  if (order.role > lastOf(Role{})) return Refusal::role;
  if (order.kind == Order::Kind::make && recipeFor(order.material) == nullptr) return Refusal::material;
  const auto& what = core::kind(order.material);
  if (order.kind == Order::Kind::gather && order.material != Tile::trunk && !inGround(order.material))
    return Refusal::material;
  if (order.kind == Order::Kind::wall && !what.solid) return Refusal::material;
  const bool builds = !floorsOf(order.kind).empty();
  if (builds && (!what.solid || what.digging == 0)) return Refusal::material;
  if (orderKinds.at(which).size) {
    const auto [wide, tall] = order.size;
    if (wide > longestSide || tall > longestSide) return Refusal::large;
    if (wide < 1 || tall < 1 || (builds && !fits(order.kind, order.size))) return Refusal::small;
    // So that sums with it can't overflow
    if (!World::holds(World::placeOf(order.at.x, order.at.y))) return Refusal::far;
  }
  return Refusal::none;
}

Refusal Sim::refusalHere(const Order& order) {
  const auto [x, y] = order.at;
  if (order.kind == Order::Kind::join) {
    if (!World::holds(World::placeOf(x, y))) return Refusal::far;
    return kind(world.front(x, y)).solid ? Refusal::solid : Refusal::none;
  }
  if (const auto* who = person(order.person); who == nullptr || !who->alive()) return Refusal::person;
  if (order.kind == Order::Kind::dig) return isUnderChest(order.at) ? Refusal::chest : Refusal::none;
  if (order.kind == Order::Kind::field) // whatever row it's in, as it needs all of the sky over it
    return home.x >= x - 1 && home.x <= x + order.size.wide ? Refusal::chest : Refusal::none;
  if (floorsOf(order.kind).empty()) return Refusal::none;
  const bool overChest =
      home.x >= x - 1 && home.x <= x + order.size.wide && home.y >= y - 1 && home.y <= y + order.size.tall;
  return overChest ? Refusal::chest : Refusal::none;
}

bool Sim::opensRight(Point corner, Size size) {
  const auto isRight = [&](const Opening& each) { return each.at.x > corner.x; };
  // The land may have changed since the others chose
  for (const auto which : goalsAt(corner)) {
    const auto& goal = shared[which].goal;
    const auto door = std::ranges::find(goal.openings, Tile::door, &Opening::what);
    if (goal.corner == corner && goal.size == size && door != goal.openings.end()) return isRight(*door);
  }
  const auto open = [&](bool right) {
    const auto x = right ? corner.x + size.wide : corner.x - 1, y = corner.y + size.tall - 1;
    const auto out = right ? x + 1 : x - 1;
    const auto* there = world.thingAt(x, y);
    if (there != nullptr && there->what == Tile::door) return 3;
    return (blocked(world, {out, y}) ? 0 : 1) + (blocked(world, {out, y - 1}) ? 0 : 1);
  };
  const auto toLeft = open(false);
  return open(true) > toLeft;
}

std::vector<Job> Sim::partsAt(std::span<const Job::Kind> floors, Point corner, Size size, Tile material) {
  std::vector<Job> parts;
  const auto count = static_cast<std::int32_t>(floors.size());
  auto under = corner.y + size.tall; // the row that each stands on
  bool right = false;
  for (std::int32_t floor = 0; floor < count; ++floor) {
    const Size inside{size.wide, tallOf(floor, count, size.tall)};
    const Point top{corner.x, under - inside.tall};
    Job part{.kind = floors[static_cast<std::size_t>(floor)],
             .at = top,
             .material = material,
             .corner = top,
             .size = inside};
    if (floor == 0) {
      right = opensRight(top, inside);
      part.openings.push_back({Tile::door, {right ? top.x + size.wide : top.x - 1, under - 1}});
    }
    // On the side away from the door
    const auto across = right ? top.x : top.x + size.wide - 1;
    if (floor > 0) part.openings.push_back({Tile::hatch, {across, under}});
    if (floor + 1 < count) part.openings.push_back({Tile::hatch, {across, top.y - 1}});
    parts.push_back(std::move(part));
    under = top.y - 1;
  }
  return parts;
}

bool Sim::order(const Order& order) {
  if (refusal(order) != Refusal::none) return false;
  orders.emplace(order.tick, order);
  return true;
}

Sim::Preview Sim::preview(const Order& order) {
  Preview found{.why = refusal(order), .door = std::nullopt, .hatch = std::nullopt};
  if (found.why != Refusal::none) return found;
  found.why = refusalHere(order);
  if (found.why == Refusal::person && person(order.person) == nullptr) { // unless they'll have joined by then
    const auto joining = std::ranges::count_if(orders, [&](const auto& waiting) {
      return waiting.first <= order.tick && waiting.second.kind == Order::Kind::join;
    });
    if (order.person > 0 && order.person <= people.size() + static_cast<std::size_t>(joining))
      found.why = Refusal::none;
  }
  for (const auto& part : partsAt(floorsOf(order.kind), order.at, order.size, order.material)) {
    for (const auto& [what, at] : part.openings) (what == Tile::door ? found.door : found.hatch) = at;
  }
  return found;
}

const Person* Sim::person(std::uint32_t number) const {
  return number >= 1 && number <= people.size() ? &people[number - 1] : nullptr;
}

void Sim::tick() {
  ++ticks;
  while (!orders.empty() && orders.begin()->first == ticks) {
    obey(orders.begin()->second);
    orders.erase(orders.begin());
  }
  std::uint32_t number = 0;
  for (auto& person : people) {
    ++number;
    if (!person.alive()) continue;
    if (person.doing != Person::Doing::nothing) {
      if (person.end > ticks) continue;
      finish(person, number);
    }
    // Only between two things, so that nobody dies in the middle of a meal
    if (person.levels.kill(ticks)) {
      die(person, number);
      continue;
    }
    choose(person, number);
  }
  growPlants();
  bearFruit();
  inspect();
  if (ticks % remembering == 0) world.forget();
}

void Sim::obey(const Order& order) {
  if (refusalHere(order) != Refusal::none) return;
  if (order.kind == Order::Kind::join) {
    Person joining;
    joining.at = joining.to = order.at;
    joining.levels = arriving(static_cast<std::uint32_t>(people.size() + 1));
    people.push_back(std::move(joining));
    ++living;
    presence.enter(static_cast<std::uint32_t>(people.size()), order.at);
    return;
  }
  auto& person = people[order.person - 1];
  switch (order.kind) {
  case Order::Kind::walk: person.jobs.push_back({Job::Kind::walk, order.at}); break;
  case Order::Kind::dig: person.jobs.push_back({Job::Kind::dig, order.at}); break;
  case Order::Kind::unload: person.jobs.push_back({Job::Kind::unload, home}); break;
  case Order::Kind::place:
    person.jobs.push_back({Job::Kind::place, order.at, order.material});
    note(person.jobs.back(), order.person);
    break;
  case Order::Kind::clear: {
    // Which is the way to be rid of one, or builders would only mend it
    const auto gone = std::erase_if(shared, [&order](const Shared& each) {
      const auto& [corner, size] = std::tie(each.goal.corner, each.goal.size);
      if (each.goal.isField()) // which has no walls
        return corner.x >= order.at.x && corner.x + size.wide <= order.at.x + order.size.wide &&
               corner.y >= order.at.y && corner.y < order.at.y + order.size.tall;
      return corner.x > order.at.x && corner.x + size.wide < order.at.x + order.size.wide &&
             corner.y > order.at.y && corner.y + size.tall <= order.at.y + order.size.tall;
    });
    if (gone > 0) listAll();
    // From whichever side is nearer to where they'll be by then
    const auto from = person.jobs.empty() ? person.at.x : person.jobs.back().at.x;
    const auto [left, top] = order.at;
    const auto right = left + order.size.wide - 1;
    const bool fromRight = std::abs(std::int64_t{from} - right) < std::abs(std::int64_t{from} - left);
    person.jobs.push_back({.kind = Job::Kind::clear,
                           .at = {fromRight ? right : left, top},
                           .corner = order.at,
                           .size = order.size,
                           .fromRight = fromRight});
    break;
  }
  case Order::Kind::give: person.carried.add(order.material, mostInSlot); break;
  case Order::Kind::make:
    person.jobs.push_back(
        {Job::Kind::make, person.jobs.empty() ? person.at : person.jobs.back().at, order.material});
    break;
  case Order::Kind::stop:
    person.jobs.clear();
    startOver(person);
    if (person.doing != Person::Doing::moving) person.doing = Person::Doing::nothing;
    break;
  case Order::Kind::wall: person.jobs.push_back({Job::Kind::wall, order.at, order.material}); break;
  case Order::Kind::fetch: person.jobs.push_back({Job::Kind::fetch, home, order.material}); break;
  case Order::Kind::build:
  case Order::Kind::home:
  case Order::Kind::house:
    for (const auto& part : partsAt(floorsOf(order.kind), order.at, order.size, order.material))
      pursue(person, order.person, part);
    break;
  case Order::Kind::field: {
    const Point corner{order.at.x, order.at.y + order.size.tall - 1};
    pursue(person, order.person,
           {.kind = Job::Kind::field,
            .at = corner,
            .material = Tile::grain,
            .corner = corner,
            .size = {order.size.wide, 1}});
    break;
  }
  case Order::Kind::gather: // from the chest, which is nowhere to look, so they choose where when they start
    person.jobs.push_back(
        {.kind = Job::Kind::gather, .at = home, .material = order.material, .left = mostInSlot});
    note(person.jobs.back(), order.person);
    break;
  case Order::Kind::pick: person.jobs.push_back({Job::Kind::pick, order.at}); break;
  case Order::Kind::role: person.role = order.role; break;
  case Order::Kind::join: break; // seen to above
  }
  if (order.kind != Order::Kind::give && order.kind != Order::Kind::role)
    person.posted = order.kind == Order::Kind::walk || order.kind == Order::Kind::stop;
}

void Sim::die(Person& person, std::uint32_t number) {
  presence.leave(number, person.at);
  --living;
  person.jobs.clear(); // so that others see to what they were on, and nothing is kept for them
  startOver(person);
  // Where they fell, for anyone who comes by. Only their pickaxe goes with them, as it's no kind of tile.
  for (const auto& stack : person.carried.stacks())
    world.let(person.at.x, person.at.y, stack.what, stack.count);
  person.carried = Inventory(person.carried.size());
  person.doing = Person::Doing::dead;
  person.to = person.at;
  person.start = person.end = ticks;
}

void Sim::finish(Person& person, std::uint32_t number) {
  if (person.doing == Person::Doing::moving) {
    presence.move(number, person.at, person.to);
    const auto from = std::exchange(person.at, person.to);
    pullUp(person, number, from);
    collect(person, number);
    // Seen to here, as they may be about to fall from it
    if (!person.jobs.empty() && person.jobs.front().kind == Job::Kind::walk &&
        person.jobs.front().at == person.at) {
      drop(person);
    }
  } else if (person.doing == Person::Doing::placing) {
    // If it can't be done any more, choose() sees to why
    const auto job = person.jobs.front();
    const bool ordered = job.kind == Job::Kind::place; // and not just to get higher
    const auto at = person.to;
    if (job.kind == Job::Kind::craft) {
      if (person.carried.has(Tile::bench) && world.front(at.x, at.y) == Tile::air) {
        person.carried.remove(Tile::bench);
        world.set(at.x, at.y, Tile::bench, number);
      }
      person.doing = Person::Doing::nothing;
      return;
    }
    if (job.kind == Job::Kind::wall) {
      if (canPlace(person, job) && placesFrom(world, person.at, at, Tile::air)) {
        person.carried.remove(job.material);
        world.setBack(at.x, at.y, job.material, number);
        drop(person);
      }
      person.doing = Person::Doing::nothing;
      return;
    }
    const bool climbing = !person.path.empty() && person.path.back().how == How::ladder;
    const auto material = ordered ? job.material : climbing ? Tile::ladder : leastMissed(person);
    const bool solid = core::kind(material).solid; // or nobody is in the way
    if (ordered ? canPlace(person, job) && placesFrom(world, person.at, at, material) &&
                      !(solid && taken(at, number))
                : canBuild(person, number, at, material) && !(solid && passThrough(at, number))) {
      person.carried.remove(material);
      if (world.front(at.x, at.y) == Tile::fruit) world.let(at.x, at.y, Tile::fruit, 1);
      if (bears(material)) takeUp(person, number, at); // or it would end up on top
      if (isThing(material)) {
        const Thing thing{.what = material, .x = at.x, .y = at.y, .by = number};
        for (auto y = at.y; thing.covers(at.x, y); --y) {
          for (auto x = at.x; thing.covers(x, y); ++x) world.set(x, y, Tile::air, number); // leaves
        }
        world.put(thing);
      } else {
        world.set(at.x, at.y, plantedAs(material), number);
      }
      // With no way they're on, it's the floor of what they're clearing
      if (!ordered && !person.path.empty()) litterWith(person, at);
      if (isSeed(material)) {
        const auto takes = material == Tile::fruit ? growsIn : ripeIn;
        const auto lasting = takes(world.from(), at.x, at.y, static_cast<std::uint32_t>(ticks));
        plants.emplace(ticks + lasting, Plant{.tick = ticks + lasting, .at = at, .planter = number});
      }
      if (!ordered && solid) {
        for (auto& each : person.jobs) {
          if (each.cleared(at)) each.restart();
        }
      }
      if (person.at == at && solid) lift(at, number);
      if (ordered) {
        drop(person);
        // Any more they have go in too, if they thought of it themselves
        if (job.part == Job::Part::need && material == Tile::fruit &&
            person.carried.count(material) > wantsToPack(person, material)) // and not what's to eat
          replant(person, number, at);
      } else if (!person.path.empty() && person.path.back().how == How::rise) { // which that was
        person.path.pop_back();
      }
    }
  } else if (person.doing == Person::Doing::crafting) {
    const bool near = nearBench(person.at);
    const auto kind = person.jobs.empty() ? Job::Kind::dig : person.jobs.front().kind;
    // On the way to a tree it may be a pickaxe too
    const bool gathered = kind == Job::Kind::gather && !person.jobs.front().finds() && wantsBench(person) &&
                          person.carried.count(Tile::trunk) >= woodForBench;
    if (kind == Job::Kind::make) {
      person.carried.make(*recipeFor(person.jobs.front().material));
      drop(person);
    } else if (gathered || (kind == Job::Kind::craft && !near)) {
      person.carried.make(*recipeFor(Tile::bench));
    } else {
      person.carried.make(near);
    }
  } else if (person.doing == Person::Doing::sleeping || person.doing == Person::Doing::eating) {
    ease(person, number);
  } else {
    const auto dug = world.front(person.to.x, person.to.y);
    if (dug == Tile::sapling && person.jobs.front().kind == Job::Kind::gather) {
      person.doing = Person::Doing::nothing; // someone else cut that tree, and has planted another
      return;
    }
    if (person.jobs.front().kind == Job::Kind::dig && person.to == person.jobs.front().at &&
        world.thingAt(person.to.x, person.to.y) != nullptr) {
      takeDown(person, person.to);
      next(person);
      person.doing = Person::Doing::nothing;
      return;
    }
    const bool hadNone = tilesToPlace(person) == 0;
    if (kept(dug) && !isYoung(dug) && dug != Tile::grain && core::kind(dug).digging > 0)
      person.carried.add(dug, 1); // if there's room, and nobody else got it first
    const Point over{person.to.x, person.to.y - 1};
    const bool lay = world.lying(over.x, over.y, Tile::fruit) > 0;
    world.set(person.to.x, person.to.y, Tile::air, number);
    if (lay && core::kind(dug).solid) stir(over, number); // as it fell in
    if (dug == Tile::fruit) world.let(person.to.x, person.to.y, Tile::fruit, 1);
    if (core::kind(dug).rock) person.carried.wear();
    if (dug == Tile::trunk) fell(person, number, person.to);
    if (dug == Tile::ladder) lower(person, number, person.to);
    if (isYoung(dug) || dug == Tile::grain) unplant(person, person.to, dug);
    if (dug == Tile::grain) {
      const auto field = std::ranges::find_if(
          person.jobs, [&](const Job& each) { return each.isField() && each.covers(person.to); });
      if (field != person.jobs.end()) field->reaped = true;
    }
    // What was growing in it comes up with it
    if (const auto grew = world.front(over.x, over.y);
        core::kind(dug).solid && (isYoung(grew) || grew == Tile::grain)) {
      world.set(over.x, over.y, Tile::air, number);
      unplant(person, over, grew);
    }
    // And whatever it held up comes down
    if (core::kind(dug).solid) {
      for (const Point near :
           {over, Point{person.to.x - 1, person.to.y}, Point{person.to.x + 1, person.to.y}}) {
        const auto* thing = world.thingAt(near.x, near.y);
        if (thing != nullptr && !holdsUp(thing->what, {thing->x, thing->y})) takeDown(person, near);
      }
    }
    const auto& job = person.jobs.front();
    if (job.digs() && person.to == job.at) { // and not just something in the way
      if (job.kind == Job::Kind::gather || holeUnder(job)) {
        startOver(person); // and see to that before the next one, or go on to another tree if they need more
      } else {
        next(person);
      }
    } else if (hadNone && holeUnder(job)) {
      startOver(person); // as now they've something to fill it with
    }
    if (dug == Tile::trunk) replant(person, number, person.to);
  }
  person.doing = Person::Doing::nothing;
}

void Sim::unload(Person& person, std::uint32_t number) {
  const bool rocky = std::ranges::any_of(person.carried.stacks(),
                                         [](const Stack& stack) { return core::kind(stack.what).rock; });
  // What they're gathering for the chest, whether they were told to or took it on for someone
  Job* gathering = nullptr;
  if (person.jobs.front().part == Job::Part::need) {
    for (std::size_t i = 2; i < person.jobs.size(); ++i) {
      auto& job = person.jobs[i];
      if (job.finds() && job.part != Job::Part::step) gathering = &job;
      if (gathering != nullptr || job.part == Job::Part::work || job.part == Job::Part::step) break;
    }
  }
  if (gathering != nullptr) {
    const auto brought = person.carried.count(gathering->material);
    gathering->tries = brought > 0 ? 0 : gathering->tries + 1;
    const bool enough = brought >= gathering->left || gathering->tries > emptyTrips;
    if (enough && gathering == &person.jobs[2]) {
      person.jobs.front().part = gathering->part;
      person.jobs.erase(person.jobs.begin() + 1, person.jobs.begin() + 3); // with the way back to it
      gathering = nullptr;
    } else {
      gathering->left -= std::min(brought, gathering->left - 1);
    }
  }
  const auto then = std::ranges::find_if(
      person.jobs, [](const Job& job) { return job.part == Job::Part::work || job.part == Job::Part::step; });
  const bool needed = person.jobs.front().part == Job::Part::need;
  const bool clearing = needed && then != person.jobs.end() && then->kind == Job::Kind::clear;
  const auto tile = clearing ? leastMissed(person) : Tile::air;
  const auto tiles = tile == Tile::air ? 0 : std::min(person.carried.count(tile), mostInSlot);
  // Never so many that there's no room to dig, with a pickaxe, what the next one takes and those few tiles
  // too
  const bool bench = needed && person.carried.has(Tile::bench);
  // To work by, unless they're building, as what they carry then is for that
  const bool lights = needed && then != person.jobs.end() && then->part == Job::Part::work &&
                      (then->kind == Job::Kind::dig || then->kind == Job::Kind::clear);
  const auto torches = lights ? std::min(person.carried.count(Tile::torch), mostInSlot) : 0;
  // A bench takes a slot of those, and the wood for one takes two. Torches take one, or the coal for them.
  const auto forBench = bench ? 1U : wantsBench(person) ? 2U : 0U;
  const bool canLight = torches > 0 || person.carried.has(Tile::coal) || hoard.count(Tile::torch) > 0 ||
                        hoard.count(Tile::coal) > 0;
  const auto forLight = lights && canLight ? 1U : 0U;
  const auto forFood = 1U; // which may be lying near, too
  const auto half = (person.carried.size() - 1) / 2;
  const auto most = (half - std::min(half, forBench + forLight + forFood)) * mostInSlot;
  const auto ladders = needed ? std::min(person.carried.count(Tile::ladder), most) : 0;
  // Someone building needs what they have of these for the rest of it, and others would take it
  const auto goal = std::find_if(then, person.jobs.end(), [](const Job& job) { return job.isGoal(); });
  const bool builds = then != person.jobs.end() && (then->isGoal() || then->part == Job::Part::step) &&
                      goal != person.jobs.end() && goal->left != 0;
  const auto wood = builds ? std::min(person.carried.count(Tile::trunk), mostInSlot) : 0;
  const auto planks = builds ? std::min(person.carried.count(Tile::planks), mostInSlot) : 0;
  person.carried.remove(Tile::trunk, wood);
  person.carried.remove(Tile::planks, planks);
  person.carried.remove(tile, tiles);
  person.carried.remove(Tile::ladder, ladders);
  person.carried.remove(Tile::torch, torches);
  if (bench) person.carried.remove(Tile::bench);
  hoard.takeAll(person.carried);
  person.carried.add(Tile::trunk, wood);
  person.carried.add(Tile::planks, planks);
  person.carried.add(tile, tiles);
  person.carried.add(Tile::ladder, ladders);
  person.carried.add(Tile::torch, torches);
  if (bench) person.carried.add(Tile::bench, 1);
  if (needed && rocky) restock(person);
  if (lights && torches == 0) {
    hoard.giveTo(person.carried, Tile::torch, torchesToTake);
    if (!person.carried.has(Tile::torch)) hoard.giveTo(person.carried, Tile::coal, 1); // to make some
  }
  if (person.jobs.size() > 1) { // and not if this was all they had to do
    makeRoomToPack(person, number);
    pack(person);
  }
  // What they took back out for a pickaxe isn't brought yet
  if (gathering != nullptr) gathering->left += person.carried.count(gathering->material);
}

void Sim::restock(Person& person) {
  if (wantsBench(person)) hoard.giveTo(person.carried, Tile::bench, 1);
  // All of the wood for one or none of it, so that they aren't left carrying part of a bench
  const bool builds = wantsBench(person) && hoard.count(Tile::trunk) >= woodInBench + enoughWood;
  const auto wood = enoughWood + (builds ? woodInBench : 0);
  hoard.giveTo(person.carried, Tile::trunk, wood - std::min(wood, person.carried.count(Tile::trunk)));
  // Even with no wood yet, as they may be about to get some
  const auto tool = bestTool(
      [&](Tile what) -> std::uint64_t {
        return what == Tile::trunk ? woodInTool : hoard.count(what) + person.carried.count(what);
      },
      builds || person.carried.has(Tile::bench));
  if (tool == Tool::hands) return;
  const auto head = core::kind(tool).head;
  const auto has = person.carried.count(head);
  if (has < headInTool) hoard.giveTo(person.carried, head, headInTool - has);
}

bool Sim::nearBench(Point at) {
  for (auto y = at.y - benchReach; y <= at.y + benchReach; ++y) {
    for (auto x = at.x - benchReach; x <= at.x + benchReach; ++x) {
      if (world.front(x, y) == Tile::bench) return true;
    }
  }
  return false;
}

bool Sim::wantsBench(const Person& person) const {
  if (person.carried.has(Tile::bench)) return false;
  return std::ranges::any_of(tools, [&](const ToolKind& tool) {
    return tool.bench && hoard.count(tool.head) + person.carried.count(tool.head) >= headInTool;
  });
}

std::optional<Point> Sim::spotForBench(const Person& person) {
  auto bag = person.carried;
  if (!bag.has(Tile::bench) && !bag.make(*recipeFor(Tile::bench))) return std::nullopt;
  // With the bench still in there, so that there's a slot to pick it up again
  if (bag.best(true) == bag.best(false) || !bag.canMake(true)) return std::nullopt;
  const auto [x, y] = person.at;
  // Beside them if there's room, so that it can be seen
  for (const Point at : {Point{x - 1, y}, Point{x + 1, y}, Point{x - 1, y + 1}, Point{x + 1, y + 1},
                         Point{x - 1, y - 1}, Point{x + 1, y - 1}, Point{x, y}}) {
    if (reaches(world, person.at, at) && world.front(at.x, at.y) == Tile::air && vacant(at) &&
        blocked(world, {at.x, at.y + 1}))
      return at;
  }
  return std::nullopt;
}

bool Sim::craft(Person& person, std::uint32_t number) {
  using Doing = Person::Doing;
  const auto at = person.jobs.front().at;
  if (!reaches(world, person.at, at)) return false;
  const auto there = world.front(at.x, at.y);
  if (person.carried.tool() == Tool::hands) {
    if (nearBench(person.at)) {
      if (person.carried.canMake(true)) {
        begin(person, Doing::crafting, person.at, crafting);
        return true;
      }
    } else if (there == Tile::air && person.carried.has(Tile::bench)) {
      begin(person, Doing::placing, at, placing);
      return true;
    } else if (there == Tile::air && person.carried.count(Tile::trunk) >= woodForBench) {
      begin(person, Doing::crafting, person.at, crafting);
      return true;
    }
  }
  // Only their own, and not one that someone was told to leave here
  if (there != Tile::bench || world.changedBy(at.x, at.y) != number || !person.carried.hasRoom(Tile::bench))
    return false;
  begin(person, Doing::digging, at, core::kind(there).digging);
  return true;
}

bool Sim::wantsWood(const Person& person) const {
  const auto least = wantsBench(person) ? woodForBench : woodInTool;
  if (ticks < person.nextWood || person.carried.count(Tile::trunk) >= least) return false;
  return std::ranges::any_of(tools, [&](const ToolKind& tool) {
    return tool.head != Tile::air && person.carried.count(tool.head) >= headInTool;
  });
}

Point Sim::footIn(std::int32_t x) {
  Point foot{x, surface(world.from(), x) - 1};
  if (world.front(foot.x, foot.y) == Tile::trunk) {
    // One that was planted where the ground had been dug down starts lower
    while (world.front(foot.x, foot.y + 1) == Tile::trunk) ++foot.y;
    return foot;
  }
  // The ground may have been dug or built up since
  const auto high = foot.y - groundMoves, low = foot.y + groundMoves;
  while (foot.y > high && core::kind(world.front(foot.x, foot.y)).solid) --foot.y;
  while (foot.y < low && !core::kind(world.front(foot.x, foot.y + 1)).solid) ++foot.y;
  return foot;
}

std::optional<Point> Sim::treeIn(std::int32_t x) {
  const auto foot = footIn(x);
  return world.front(foot.x, foot.y) == Tile::trunk ? std::optional(foot) : std::nullopt;
}

std::optional<Point> Sim::nearestTree(Point from) {
  for (std::int32_t away = 0; away <= farthestTree; ++away) {
    for (const auto x : {from.x - away, from.x + away}) {
      if (!World::holds(World::placeOf(x, from.y))) continue;
      if (const auto tree = treeIn(x)) return tree;
    }
  }
  return std::nullopt;
}

std::optional<Point> Sim::furtherOut(Point from) {
  // Always away from the chest, as it's around there that they've been cut, so nobody turns back halfway
  const auto way = from.x < home.x ? -1 : 1;
  for (auto away = lookAgain; away <= farthestTree; ++away) {
    const auto x = from.x + way * away;
    if (!World::holds(World::placeOf(x, from.y))) break;
    const auto foot = footIn(x);
    const Point ground{foot.x, foot.y + 1};
    if (canDig(ground) && !blocked(world, foot)) return ground; // or it's a pit
  }
  return std::nullopt;
}

std::optional<Point> Sim::towardsTrees(Point from) {
  const auto tree = nearestTree(from);
  return tree ? tree : furtherOut(from);
}

bool Sim::isLooking(const Person& person) {
  const auto at = person.jobs.front().at;
  return canDig(at) && std::abs(at.x - person.at.x) + std::abs(at.y - person.at.y) > arrived;
}

bool Sim::canDig(Point at) { return core::kind(world.front(at.x, at.y)).solid && digsIn(at) > 0; }

std::uint32_t Sim::digsIn(Point at) {
  const auto& there = core::kind(world.front(at.x, at.y));
  return there.solid && isUnderChest(at) ? 0 : there.digging;
}

bool Sim::findTree(Person& person) {
  // Whoever builds brings enough for most of a floor, so that they don't go for each part of it
  const auto part = person.jobs.front().part;
  const auto enough =
      (part == Job::Part::step ? mostInSlot : enoughWood) + (wantsBench(person) ? woodInBench : 0);
  if (person.carried.count(Tile::trunk) >= enough) return false;
  auto& job = person.jobs.front();
  if (world.front(job.at.x, job.at.y) == Tile::trunk) return true;
  // For a pickaxe it isn't worth going far, as they can dig by hand
  const bool builds = job.part == Job::Part::step;
  if (builds && isLooking(person)) return true;
  const auto tree = builds ? towardsTrees(person.at) : nearestTree(person.at);
  if (!tree) return false;
  job.at = *tree;
  startOver(person);
  return true;
}

bool Sim::isLoose(Tile what, Point at) {
  const auto [x, y] = at;
  if (world.front(x, y) != what || world.changedBy(x, y) != 0) return false;
  if (std::abs(x - home.x) <= byChest && std::abs(y - home.y) <= byChest) return false;
  const auto over = world.front(x, y - 1);
  if (!empty(over) && !core::kind(over).solid) return false; // such as a tree
  for (const Point side : {Point{x, y - 1}, Point{x - 1, y}, Point{x + 1, y}}) {
    if (world.thingAt(side.x, side.y) != nullptr) return false;
  }
  // Others may be about to dig it too, and whoever is done first gets it
  return std::ranges::none_of(goalsNear({x - doorstep, y - footing - 1}, {x + doorstep, y}), [&](auto which) {
    const auto& goal = shared[which].goal;
    if (goal.covers(at)) return true;
    // Nor what's under a house and in front of its doors, or there'd be a pit to get past
    const auto under = y - (goal.corner.y + goal.size.tall - 1);
    return goal.kind == Job::Kind::hall && under > 0 && under <= footing && x >= goal.corner.x - doorstep &&
           x < goal.corner.x + goal.size.wide + doorstep;
  });
}

void Sim::note(const Job& job, std::uint32_t number) {
  if (job.kind == Job::Kind::fetch && job.part == Job::Part::step) asking.insert(number);
  if (job.finds()) gatherers.insert(number);
  if (job.plantsTree()) planters.insert(number);
}

bool Sim::isSought(Point at) const {
  return std::ranges::any_of(gatherers, [&](std::uint32_t number) {
    const auto& jobs = people[number - 1].jobs;
    return !jobs.empty() && jobs.front().finds() && jobs.front().at == at;
  });
}

std::optional<Point> Sim::nearestLoose(const Person& person, Tile what) {
  std::optional<Point> nearest;
  const auto away = [&](Point at) { return std::abs(at.x - person.at.x) + std::abs(at.y - person.at.y); };
  for (auto y = person.at.y - person.sight; y <= person.at.y + person.sight; ++y) {
    for (auto x = person.at.x - person.sight; x <= person.at.x + person.sight; ++x) {
      const Point at{x, y};
      if ((nearest && away(at) >= away(*nearest)) || !isLoose(what, at)) continue;
      if (!isSought(at)) nearest = at;
    }
  }
  return nearest;
}

bool Sim::seek(Person& person) {
  auto& job = person.jobs.front();
  const auto headFor = [&](Point at) {
    job.at = at;
    startOver(person);
    return true;
  };
  if (job.material == Tile::trunk) {
    if (world.front(job.at.x, job.at.y) == Tile::trunk || isLooking(person)) return true;
    const auto tree = towardsTrees(person.at);
    return tree && headFor(*tree);
  }
  if (isLoose(job.material, job.at)) return true;
  if (const auto found = nearestLoose(person, job.material)) return headFor(*found);
  // A miner leaves it at that, and goes by the mine to wherever is next
  if (person.role == Role::miner && job.part == Job::Part::work) return false;
  if (canDig(job.at)) return true; // on their way there still
  if (job.material == Tile::earth) {
    // The nearest ground that nobody has touched, as they may be up a tower, with a town all around it
    for (std::int32_t away = 0; away <= farthestTree; ++away) {
      for (const auto x : {person.at.x - away, person.at.x + away}) {
        const auto foot = footIn(x);
        if (const Point ground{foot.x, foot.y + 1}; isLoose(job.material, ground)) return headFor(ground);
      }
    }
    // Or beside it, as they may be at the bottom of an open shaft
    for (std::int32_t away = 0; away <= person.sight; ++away) {
      for (const auto x : {person.at.x - away, person.at.x + away}) {
        const auto foot = footIn(x);
        const Point ground{foot.x, foot.y + 1};
        if (person.at.y - ground.y > person.sight && canDig(ground)) return headFor(ground);
      }
    }
    return false;
  }
  Point deeper{person.at.x, person.at.y + person.sight};
  while (deeper.y < bottom && !canDig(deeper)) ++deeper.y;
  return deeper.y < bottom && headFor(deeper);
}

const Job* Sim::waitsFor(const Person& person) {
  // Asleep, say, or on the way back from that, they still want it
  const auto first = std::ranges::find_if_not(
      person.jobs, [](const Job& job) { return needFor(job.kind) || job.part == Job::Part::back; });
  if (first == person.jobs.end()) return nullptr;
  if (first->kind != Job::Kind::fetch || first->part != Job::Part::step || !core::kind(first->material).rock)
    return nullptr;
  const bool there = person.doing == Person::Doing::nothing && reaches(world, person.at, home);
  return first != person.jobs.begin() || there ? &*first : nullptr;
}

std::optional<Tile> Sim::wanted() {
  std::erase_if(asking, [&](std::uint32_t number) {
    return std::ranges::none_of(people[number - 1].jobs, [](const Job& job) {
      return job.kind == Job::Kind::fetch && job.part == Job::Part::step;
    });
  });
  std::erase_if(gatherers, [&](std::uint32_t number) {
    return std::ranges::none_of(people[number - 1].jobs, &Job::finds);
  });
  for (const auto waiting : asking) {
    const auto* job = waitsFor(people[waiting - 1]);
    if (job == nullptr) continue;
    const auto what = job->material;
    std::uint64_t needed = 0, coming = hoard.count(what);
    for (const auto each : asking) {
      if (const auto* other = waitsFor(people[each - 1]); other != nullptr && other->material == what)
        needed += std::min(other->left, mostInSlot);
    }
    for (const auto each : gatherers) {
      for (const auto& theirs : people[each - 1].jobs) {
        if (theirs.finds() && theirs.material == what) coming += theirs.left;
      }
    }
    if (needed > coming) return what;
  }
  return std::nullopt;
}

void Sim::fell(Person& person, std::uint32_t number, Point cut) {
  auto top = cut.y;
  while (world.front(cut.x, top - 1) == Tile::trunk) {
    --top;
    world.set(cut.x, top, Tile::air, number);
    person.carried.add(Tile::trunk, 1);
  }
  bool crowned = false;
  std::uint32_t falls = 0;
  for (const auto& leaf : crown) {
    const Point at{cut.x + leaf.across, top + leaf.down};
    if (!leafy(world.front(at.x, at.y))) continue;
    if (world.front(at.x, at.y) == Tile::fruit) ++falls;
    world.set(at.x, at.y, Tile::air, number);
    crowned = true;
  }
  const Point fruit{cut.x + fruiting.across, top + fruiting.down};
  std::erase_if(bearing, [fruit](const auto& each) { return each.second.at == fruit; });
  if (crowned) falls += fallsFrom(world.from(), cut.x, top, static_cast<std::uint32_t>(ticks));
  for (std::uint32_t i = 0; i < falls; ++i)
    world.let(cut.x + (i % 2 == 0 ? fruiting.across : -fruiting.across), top, Tile::fruit, 1);
}

void Sim::lower(Person& person, std::uint32_t number, Point dug) {
  // What's meant to stay may be joined to it, and only comes down with it if they were told to
  const auto& job = person.jobs.front();
  const bool all = job.kind == Job::Kind::dig && job.part == Job::Part::work && !person.tidying;
  for (const auto way : {-1, 1}) {
    for (auto y = dug.y + way; world.front(dug.x, y) == Tile::ladder && person.carried.hasRoom(Tile::ladder);
         y += way) {
      if (!all && stays({dug.x, y})) break;
      world.set(dug.x, y, Tile::air, number);
      person.carried.add(Tile::ladder, 1);
    }
  }
}

std::int32_t Sim::skyOver(Point at) const {
  return std::min(at.y, surface(world.from(), at.x)) - tallest - 2;
}

bool Sim::canGrow(Point at) {
  const auto [x, y] = at;
  if (world.front(x, y + 1) != Tile::earth || isBuiltUp(at)) return false;
  if (std::ranges::any_of(goalsAt(at), [&](auto which) {
        return shared[which].goal.isField() && shared[which].goal.covers(at);
      }))
    return false;
  for (auto across = 1 - treesApart; across < treesApart; ++across) {
    if (across == 0) continue;
    for (auto down = -tallest - 2; down <= tallest + 2; ++down) {
      const auto near = world.front(x + across, y + down);
      if (near == Tile::trunk || near == Tile::sapling) return false;
    }
  }
  // Open sky goes up from the ground there was, and a tree needs room over that
  const auto high = skyOver(at);
  for (auto up = y - 1; up >= high; --up) {
    if (!vacant({x, up})) return false;
  }
  return true;
}

bool Sim::canSow(Point at) {
  const auto [x, y] = at;
  if (world.front(x, y + 1) != Tile::earth || isBuiltUp(at)) return false;
  // Under open sky, as for a tree, but leaves let enough light through
  const auto high = skyOver(at);
  for (auto up = y; up >= high; --up) {
    if (blocked(world, {x, up})) return false;
  }
  return true;
}

void Sim::growPlants() {
  while (!plants.empty() && plants.begin()->first <= ticks) {
    auto plant = plants.begin()->second;
    plants.erase(plants.begin());
    const auto [x, foot] = plant.at;
    const bool isCrop = world.front(x, foot) == Tile::sprout;
    if (isCrop ? !canSow(plant.at) : !canGrow(plant.at)) {
      plant.tick = ticks + growAgain;
      plants.emplace(plant.tick, plant);
      continue;
    }
    if (isCrop) {
      world.set(x, foot, Tile::grain, plant.planter);
      continue;
    }
    const auto turn = static_cast<std::uint32_t>(ticks);
    const auto top = foot + 1 - tallFrom(roll(world.from(), Purpose::growing, x, foot, turn));
    for (auto y = top; y <= foot; ++y) world.set(x, y, Tile::trunk, plant.planter);
    for (const auto& leaf : crown) {
      const Point at{x + leaf.across, top + leaf.down};
      if (world.front(at.x, at.y) == Tile::air && vacant(at))
        world.set(at.x, at.y, Tile::leaves, plant.planter);
    }
    bearLater({x + fruiting.across, top + fruiting.down}, plant.planter);
  }
}

void Sim::bearLater(Point at, std::uint32_t by) {
  const auto due = ticks + ripensIn(world.from(), at.x, at.y, static_cast<std::uint32_t>(ticks));
  bearing.emplace(due, Plant{.tick = due, .at = at, .planter = by});
}

void Sim::bearFruit() {
  while (!bearing.empty() && bearing.begin()->first <= ticks) {
    const auto [tick, at, by] = bearing.begin()->second;
    bearing.erase(bearing.begin());
    const auto there = world.front(at.x, at.y);
    if (!leafy(there)) continue; // it's built over, say
    if (there == Tile::leaves) world.set(at.x, at.y, Tile::fruit, by);
    // Or it stays up there until someone takes some of those
    if (world.lying(at.x, world.rowUnder(at.x, at.y), Tile::fruit) >= mostUnder) continue;
    if (there == Tile::fruit) {
      world.set(at.x, at.y, Tile::leaves, by);
      world.let(at.x, at.y, Tile::fruit, 1);
    }
    bearLater(at, by);
  }
}

void Sim::stir(Point at, std::uint32_t by) {
  for (auto y = at.y; y > at.y - highestOver && !bears(world.front(at.x, y)); --y) {
    if (world.front(at.x, y) != Tile::fruit) continue;
    const Point ripe{at.x, y};
    const auto isIt = [ripe](const auto& each) { return each.second.at == ripe; };
    if (std::ranges::none_of(bearing, isIt)) bearLater(ripe, by);
    return;
  }
}

void Sim::takeUp(Person& person, std::uint32_t number, Point at, Tile what, std::uint32_t most) {
  for (std::size_t i = 0; i < kinds.size(); ++i) {
    const auto each = static_cast<Tile>(i);
    const auto here = what == Tile::air || what == each ? world.lying(at.x, at.y, each) : 0;
    if (here == 0) continue;
    const auto wanted = std::min(here, most);
    world.pickUp(at.x, at.y, each, wanted - person.carried.add(each, wanted));
    if (each == Tile::fruit) stir(at, number);
  }
}

void Sim::collect(Person& person, std::uint32_t number) {
  const auto& [x, y] = person.at;
  if (world.chunk(World::placeOf(x, y)).piles.empty()) return;
  for (std::size_t i = 0; i < kinds.size(); ++i) {
    const auto what = static_cast<Tile>(i);
    if (what != Tile::air && !isSeed(what) && world.lying(x, y, what) > 0)
      takeUp(person, number, person.at, what);
  }
}

void Sim::unplant(Person& person, Point at, Tile grew) {
  uproot(at);
  const auto what = givenBy(grew);
  if (const auto left = person.carried.add(what, grew == Tile::grain ? harvest : 1); left > 0)
    world.let(at.x, at.y, what, left);
}

std::optional<Point> Sim::nearestLying(Point from, std::int32_t within, Tile what, std::uint32_t number) {
  std::optional<Point> nearest;
  const auto first = World::placeOf(from.x - within, from.y - within);
  const auto last = World::placeOf(from.x + within, from.y + within);
  for (auto y = first.y; y <= last.y; ++y) {
    for (auto x = first.x; x <= last.x; ++x) {
      for (const auto& pile : world.chunk({x, y}).piles) {
        const Point at{pile.x, pile.y};
        if (pile.what != what || std::abs(at.x - from.x) > within || std::abs(at.y - from.y) > within)
          continue;
        if (nearest && stepsLeft(from, at) >= stepsLeft(from, *nearest)) continue;
        if (othersAt(at, number) < pile.count) nearest = at;
      }
    }
  }
  return nearest;
}

void Sim::uproot(Point at) {
  std::erase_if(plants, [at](const auto& each) { return each.second.at == at; });
}

void Sim::replant(Person& person, std::uint32_t number, Point cut) {
  const bool has = person.carried.has(Tile::fruit);
  const auto lying = has ? std::nullopt : nearestLying(cut, plantingReach, Tile::fruit, number);
  const auto spot = [&]() -> std::optional<Job> {
    if (!has && !lying) return std::nullopt;
    for (std::int32_t away = 0; away <= plantingReach; ++away) {
      for (const auto x : {cut.x - away, cut.x + away}) {
        const auto foot = away == 0 ? cut : footIn(x);
        Job job{.kind = Job::Kind::place, .at = foot, .material = Tile::fruit};
        // Not where they're about to dig, or to clear a room
        const Point under{foot.x, foot.y + 1}, over{foot.x, foot.y - 1};
        const bool wanted = std::ranges::any_of(person.jobs, [&](const Job& each) {
          return each.covers(foot) || each.clears(foot) || each.clears(under) || each.clears(over) ||
                 (each.kind == Job::Kind::dig && (each.at == foot || each.at == under));
        });
        if (!wanted && hasSpot(job.material, foot)) return job;
      }
    }
    return std::nullopt;
  }();
  if (spot && person.jobs.empty()) {
    person.jobs.push_back(*spot);
    note(*spot, number);
    // If it presses, they eat before either, and then there may be none left to plant
    if (lying)
      putOff(person.jobs, {.kind = Job::Kind::pick, .at = *lying, .material = Tile::fruit, .left = 1},
             person.at);
    startOver(person);
  } else if (!person.jobs.empty()) {
    if (spot) {
      putOff(person.jobs, *spot, person.at);
      startOver(person);
    }
    packUp(person, number, spot ? 1 : 0);
  }
}

bool Sim::vacant(Point at) {
  return empty(world.front(at.x, at.y)) && at != home && world.thingAt(at.x, at.y) == nullptr;
}

bool Sim::holdsUp(Tile thing, Point at) {
  const auto [x, y] = at;
  if (thing == Tile::torch)
    return blocked(world, {x, y + 1}) || blocked(world, {x - 1, y}) || blocked(world, {x + 1, y}) ||
           core::kind(world.back(x, y)).solid;
  for (auto across = 0; across < core::kind(thing).wide; ++across) {
    if (!blocked(world, {x + across, y + 1})) return false;
  }
  return true;
}

void Sim::takeDown(Person& person, Point at) {
  const auto thing = *world.thingAt(at.x, at.y);
  person.carried.add(thing.what, 1);
  world.take(at.x, at.y);
}

std::uint32_t Sim::workAt(const Job& job, Point at) {
  if (job.kind == Job::Kind::dig && at == job.at) {
    if (const auto* thing = world.thingAt(at.x, at.y)) return core::kind(thing->what).digging;
  }
  return digsIn(at);
}

bool Sim::canPlace(const Person& person, const Job& job) {
  return person.carried.has(job.material) &&
         (job.kind == Job::Kind::wall ? hasWallSpot(job.at) : hasSpot(job.material, job.at));
}

bool Sim::hasWallSpot(Point at) {
  const auto [x, y] = at;
  if (blocked(world, at) || world.back(x, y) != Tile::air) return false;
  return std::ranges::any_of(
      std::to_array<Point>({{x, y + 1}, {x - 1, y}, {x + 1, y}, {x, y - 1}}),
      [&](Point side) { return blocked(world, side) || world.back(side.x, side.y) != Tile::air; });
}

bool Sim::hasSpot(Tile what, Point at) {
  const auto [x, y] = at;
  if (!vacant(at)) return false;
  if (isThing(what)) {
    const auto& size = core::kind(what);
    for (auto up = 0; up < size.tall; ++up) {
      for (auto across = 0; across < size.wide; ++across) {
        if (!vacant({x + across, y - up})) return false;
      }
    }
    return holdsUp(what, at);
  }
  if (what == Tile::bench) return blocked(world, {x, y + 1});
  if (what == Tile::fruit) return canGrow(at);
  if (what == Tile::grain) return canSow(at);
  // A ladder can carry on from another
  if (what == Tile::ladder && (climbs(world, {x, y - 1}) || climbs(world, {x, y + 1}))) return true;
  // The frame of a door holds up what's over it, or a room with one on both sides would have no walls to
  // start the roof from
  if (const auto* under = world.thingAt(x, y + 1); under != nullptr && under->what == Tile::door) return true;
  return std::ranges::any_of(std::to_array<Point>({{x, y + 1}, {x - 1, y}, {x + 1, y}, {x, y - 1}}),
                             [&](Point side) {
                               const auto there = world.front(side.x, side.y);
                               return core::kind(there).solid || there == Tile::hatch;
                             });
}

void Sim::next(Person& person) {
  auto& job = person.jobs.front();
  if (!job.advance()) {
    bool holes = false;
    if (job.kind == Job::Kind::clear && !job.again) {
      auto each = job;
      each.at.y = job.corner.y + job.size.tall - 1;
      for (each.at.x = job.corner.x; !holes && each.clears(each.at); ++each.at.x)
        holes = holeUnder(each).has_value();
    }
    if (!holes) {
      drop(person);
      return;
    }
    job.again = true;
    job.restart();
  }
  startOver(person);
}

void Sim::giveUp(Person& person) {
  if (needFor(person.jobs.front().kind)) { // there's no way there, and it won't wait
    makeDo(person);
    return;
  }
  if (auto& job = person.jobs.front();
      job.finds() && job.part != Job::Part::step && person.carried.has(job.material)) {
    job = {.kind = Job::Kind::unload, .at = home, .part = job.part}; // they bring what they did find
    startOver(person);
    return;
  }
  if (person.jobs.front().part != Job::Part::need) {
    next(person);
    return;
  }
  const auto kind = person.jobs.front().kind;
  // They can do without, by hand or unplanted
  if (kind == Job::Kind::gather || kind == Job::Kind::place || kind == Job::Kind::pick) {
    drop(person);
    return;
  }
  giveUpNeed(person.jobs);
  startOver(person);
}

std::optional<Point> Sim::holeUnder(const Job& job) {
  if (job.kind != Job::Kind::clear) return std::nullopt;
  const auto [x, y] = job.at;
  const Point under{x, y + 1};
  if (job.clears(under) || under == home || world.thingAt(under.x, under.y) != nullptr) return std::nullopt;
  if (world.front(x, y) != Tile::air || stands(world, job.at)) return std::nullopt;
  return under;
}

Sim::Aim Sim::aim(const Person& person) {
  const auto& job = person.jobs.front();
  const auto hole = holeUnder(job);
  if (!hole) return {.at = job.at};
  if (tilesToPlace(person) > 0) return {.at = *hole, .hole = true};
  std::optional<Point> nearest;
  if (job.again) {
    // Only what can be reached from the floor, as they've nothing to climb with
    for (const auto y : {job.at.y - 1, job.at.y}) {
      for (auto x = job.corner.x - person.sight; x < job.corner.x + job.size.wide + person.sight; ++x) {
        const auto& there = core::kind(world.front(x, y));
        if (!there.solid || digsIn({x, y}) == 0 || job.clears({x, y})) continue;
        if (!nearest || stepsLeft(job.at, {x, y}) < stepsLeft(job.at, *nearest)) nearest = Point{x, y};
      }
    }
  }
  return {.at = nearest.value_or(*hole), .hopeless = !nearest};
}

bool Sim::fills(Point at) {
  const auto there = world.front(at.x, at.y);
  return vacant(at) || (core::kind(there).solid && at != home);
}

bool Sim::canBuild(const Person& person, std::uint32_t number, Point at, Tile what) {
  if (what == Tile::ladder)
    return person.carried.count(Tile::ladder) > 0 && stands(world, person.at) && fills(at) &&
           !blocked(world, at);
  if (at == person.at && blocked(world, {at.x, at.y - 1})) return false;
  return tilesToPlace(person) > 0 && stands(world, person.at) && fills(at) && !blocked(world, at) &&
         !stayIn(at, number);
}

std::optional<Sim::Missing> Sim::missing(const Person& person) {
  if (!person.making || person.path.empty()) return std::nullopt;
  const auto [to, how] = person.path.back();
  switch (how) {
  case How::rise: return Missing{.at = person.at, .what = leastMissed(person)};
  case How::ladder:
    if (climbs(world, person.at)) return std::nullopt;
    return Missing{.at = person.at, .what = Tile::ladder};
  case How::walk:
  case How::bridge:
    // With nothing to place they just go
    if (stands(world, to) || tilesToPlace(person) == 0) return std::nullopt;
    return Missing{.at = {to.x, to.y + 1}, .what = leastMissed(person)};
  case How::up:
  case How::drop:
  case How::climb:
  case How::scale:
  case How::fall: return std::nullopt;
  }
  return std::nullopt;
}

template <typename Is> bool Sim::anyoneNear(Point at, const Is& is) const {
  // Someone on their way in is still listed where they came from, which may be the next chunk
  const auto first = World::placeOf(at.x - 1, at.y - 1);
  const auto last = World::placeOf(at.x + 1, at.y + 1);
  for (auto y = first.y; y <= last.y; ++y) {
    for (auto x = first.x; x <= last.x; ++x) {
      for (const auto number : presence.in({x, y}).people) {
        if (is(number, people[number - 1])) return true;
      }
    }
  }
  return false;
}

bool Sim::stayIn(Point at, std::uint32_t by) const {
  if (people[by - 1].at == at) return false;
  return anyoneNear(at, [&](std::uint32_t number, const Person& person) {
    return number != by && person.at == at && person.doing != Person::Doing::moving;
  });
}

bool Sim::passThrough(Point at, std::uint32_t by) const {
  return anyoneNear(at, [&](std::uint32_t number, const Person& person) {
    return number != by && person.doing == Person::Doing::moving && (person.at == at || person.to == at);
  });
}

void Sim::lift(Point at, std::uint32_t by) {
  const Point top{at.x, at.y - 1};
  const auto here = presence.in(World::placeOf(at.x, at.y)).people; // a copy, as they may leave the chunk
  for (const auto number : here) {
    auto& person = people[number - 1];
    if (person.at != at) continue;
    presence.move(number, at, top);
    person.at = top;
    if (number == by) continue; // that was their next step, if they're making a way
    person.path.clear();        // which doesn't start from here
    // What they were doing may be out of reach now, unless they're done with it
    if (person.end != ticks) person.doing = Person::Doing::nothing;
  }
}

namespace {

/** For a way with nothing dug or placed, only climbed */
Means climbing(std::function<bool(Point)> willDo) {
  return {.digging = [](Point) { return 0U; },
          .fills = [](Point) { return false; },
          .tiles = 0,
          .ladders = 0,
          .hangs = [](Point) { return false; },
          .willDo = std::move(willDo),
          .scales = true};
}

}

std::optional<std::vector<Step>> Sim::look(Person& person, std::uint32_t number) {
  const auto& job = person.jobs.front();
  const auto kind = job.kind;
  auto [target, hole, hopeless] = aim(person);
  const bool places = job.places();
  const auto material = kind == Job::Kind::wall ? Tile::air : job.material; // which is never in the way
  const bool digs = job.digs();
  bool into =
      kind == Job::Kind::walk || needFor(kind).has_value(); // the tile itself, and not just next to it
  // With no way there, whoever is above ground walks as far as they can before they make the rest of it.
  // Below it that's mostly a dead end, and they'd rather dig from where they are. And only to somewhere
  // closer than they've been, or they could go back and forth.
  const bool outside = world.back(person.at.x, person.at.y) == Tile::air;
  Search::Closest closest{.within = std::min(person.closest, stepsLeft(person.at, target))};
  const auto goCloser = [&] {
    person.closest = closest.within;
    return std::move(closest.path);
  };
  const bool tree = kind == Job::Kind::gather && !hole && (!job.finds() || material == Tile::trunk);
  if (!digs || tree) {
    auto open = search.find(
        world, person.at, target,
        [&](Point at) {
          if (places) return placesFrom(world, at, target, material);
          return into ? at == target : stands(world, at) && reaches(world, at, target);
        },
        true, outside ? &closest : nullptr);
    person.making = false;
    if (open) return open;
  }
  if (person.tidying && job.part == Job::Part::work) return std::nullopt;
  if (tree && !closest.path.empty()) return goCloser();
  bool intoMine = false;
  if (!digs) {
    // Nor is anything they pick up along the way worth digging for, but they may climb
    if (places || (kind == Job::Kind::pick && job.part == Job::Part::need)) {
      const auto willDo = [&](Point at) {
        return places ? placesFrom(world, at, target, material) : reaches(world, at, target);
      };
      return search.mend(world, person.at, target, climbing(willDo));
    }
    // Back to the mine first, if there's some near, as that has a way to everywhere else
    if (const auto way = nearestWay(person)) {
      target = *way;
      into = true;
      intoMine = true;
    }
  }
  person.making = true;
  const bool goesUp =
      kind == Job::Kind::unload || kind == Job::Kind::gather || kind == Job::Kind::fetch || job.cannotWait();
  const bool hurries = !digs && job.cannotWait();
  // With no pickaxe they climb then, or by comparison with digging they'd fill everything in
  const bool byHand = hurries && person.carried.tool() == Tool::hands;
  const auto left = stepsLeft(person.at, target);
  // With no way to mend the last time, there's hardly ever one a few steps on, and it takes long to look. So
  // they do when they set off, when something is wrong with the way they're on, and each time they've come a
  // good bit closer.
  const bool mends = !digs && person.carried.has(Tile::ladder) &&
                     (!person.path.empty() || left / mendingEvery < person.closest / mendingEvery);
  if (left < person.closest) {
    person.closest = left;
    person.tries = 0;
  } else if (++person.tries > (goesUp ? patienceHome : patience)) {
    return std::nullopt;
  }
  // These are asked about every tile in sight, so they only go through the jobs if there's a room in them
  const bool clearing = std::ranges::contains(person.jobs, Job::Kind::clear, &Job::kind);
  std::vector<Job> rooms; // near them, that they're on or that are the society's
  std::ranges::copy_if(person.jobs, std::back_inserter(rooms), &Job::isGoal);
  const auto beyond = person.sight + 3;
  const auto near =
      goalsNear({person.at.x - beyond, person.at.y - beyond}, {person.at.x + beyond, person.at.y + beyond});
  const auto known =
      near | std::views::transform([this](auto which) -> const Job& { return shared[which].goal; });
  std::ranges::copy_if(known, std::back_inserter(rooms), [&](const Job& each) {
    if (std::ranges::any_of(person.jobs, [&each](const Job& job) { return job.isSame(each); })) return false;
    const auto [x, y] = each.corner;
    const auto sees = person.sight + 2; // with its walls
    return x - person.at.x <= sees && person.at.x - (x + each.size.wide) <= sees && y - person.at.y <= sees &&
           person.at.y - (y + each.size.tall) <= sees;
  });
  // And what the things near them stand on, or a bed would be gone as soon as anyone came home under it
  std::vector<Point> footings;
  const auto first = World::placeOf(person.at.x - person.sight - 1, person.at.y - person.sight - 1);
  const auto last = World::placeOf(person.at.x + person.sight + 1, person.at.y + person.sight + 1);
  for (auto down = first.y; down <= last.y; ++down) {
    for (auto across = first.x; across <= last.x; ++across) {
      for (const auto& thing : std::as_const(world).things({across, down})) {
        // Which the wall behind holds up
        if (thing.what == Tile::torch && core::kind(world.back(thing.x, thing.y)).solid) continue;
        for (auto x = thing.x; x < thing.x + core::kind(thing.what).wide; ++x)
          footings.push_back({x, thing.y + 1});
      }
    }
  }
  const auto digging = [&](Point at) {
    // The floor of where they're going has to be there when they arrive
    const bool floor = !digs && at == Point{target.x, target.y + 1};
    // And they leave the floor of a room alone once they're done with it
    const bool done =
        clearing && std::ranges::any_of(person.jobs, [at](const Job& each) { return each.floored(at); });
    // As if they had a pickaxe, or by hand they'd rather go anywhere than through rock, and get nowhere
    if (floor || done) return 0U;
    // But not when they have to eat, as they could starve on the way
    const auto what = world.front(at.x, at.y);
    const auto ordinarily = digsIn(at);
    const auto takes = hurries && ordinarily > 0 ? ticksToDig(what, person.carried.tool()) : ordinarily;
    // They may go through a room, and mend it after if they're building it, but they'd rather go around.
    // Until it has a door, that's only what someone put there.
    const bool built = takes > 0 && std::ranges::any_of(rooms, [&](const Job& each) {
                         return each.keeps(at) &&
                                (each.isField() || world.changedBy(at.x, at.y) != 0 || isDoor(wayIn(each)));
                       });
    const bool holding = takes > 0 && std::ranges::contains(footings, at);
    return built || holding ? takes + mending : takes;
  };
  const auto willDo = [&](Point at) {
    if (hole) return floorsFrom(world, at, target);
    if (at == target) return true;
    if (into) return false;
    if (reaches(world, at, target)) return true;
    const auto corner = digs ? closedCorner(world, at, target) : std::nullopt;
    return corner && digging(*corner) > 0;
  };
  // Not in the part of a room they've cleared, even on the way to the chest and back. What they place further
  // down they'll come to later. If there's no other way home they do, and clear it again after. And not where
  // someone else is, if it's near. From further away they may be gone by the time it matters.
  // Nor in a room that's done, as nobody would dig it out again, unless they've no other way home at all.
  const auto free = [&](Point at) {
    // In the open they fill holes and cross small gaps, and don't build up into the sky, which takes a ladder
    if (world.back(at.x, at.y) == Tile::air && at.y < surface(world.from(), at.x) - highestFill) return false;
    const bool lost = goesUp && person.tries > patience;
    if (!lost && std::ranges::any_of(rooms, [&](const Job& each) {
          return each.left == 0 && each.covers(at) && !each.keeps(at);
        }))
      return false;
    const bool stuck = goesUp && person.tries >= wandering;
    if (clearing && !stuck &&
        std::ranges::any_of(person.jobs, [at](const Job& each) { return each.cleared(at); }))
      return false;
    return fills(at) && (std::abs(at.x - person.at.x) > 1 || !stayIn(at, number));
  };
  const Means means{.digging = digging,
                    .fills = free,
                    .tiles = byHand ? 0 : tilesToPlace(person),
                    .ladders = person.carried.count(Tile::ladder),
                    .hangs = [this](Point at) { return fills(at); },
                    .willDo = willDo,
                    .within = person.tries < wandering ? UINT32_MAX : person.closest,
                    .passing = !hole};
  if (mends) {
    if (auto mended = search.mend(world, person.at, target, means)) return mended;
  }
  if (!digs && !intoMine && !closest.path.empty()) return goCloser();
  return search.ahead(world, person.at, target, person.sight, means);
}

std::uint32_t Sim::workNear(const Person& person) {
  const auto [x, y] = person.at;
  std::uint32_t sum = 0;
  for (auto down = -lightReach; down <= lightReach; ++down) {
    const auto wide = lightReach - std::abs(down);
    for (auto across = -wide; across <= wide; ++across) {
      const Point at{x + across, y + down};
      const bool wanted = std::ranges::any_of(person.jobs, [at](const Job& job) {
        return job.part == Job::Part::work &&
               ((job.kind == Job::Kind::dig && job.at == at) || job.clears(at));
      });
      if (wanted) sum += ticksToDig(world.front(at.x, at.y), person.carried.tool());
    }
  }
  return sum;
}

bool Sim::lightUp(Person& person) {
  const auto& job = person.jobs.front();
  const bool works =
      job.part == Job::Part::work && (job.kind == Job::Kind::dig || job.kind == Job::Kind::clear);
  if (!works || std::ranges::any_of(person.jobs, &Job::isGoal)) return false;
  const auto& recipe = *recipeFor(Tile::torch);
  const bool has = person.carried.has(Tile::torch);
  // Not out of the wood for their next pickaxe
  const bool spare = person.carried.tool() != Tool::hands || person.carried.count(Tile::trunk) > woodInTool;
  if (!has && !(spare && person.carried.canMake(recipe))) return false;
  if (isLit(world, person.at) || workNear(person) * darkness / 100 < lightWorth) return false;
  // Over their head if there's room, out of the way of anyone building there
  const auto [x, y] = person.at;
  for (const Point at : {Point{x, y - 1}, Point{x, y}}) {
    if (!hasSpot(Tile::torch, at) || !placesFrom(world, person.at, at, Tile::torch)) continue;
    const Point over{at.x, at.y - 1};
    if (job.clears(over) && !job.clears(at)) continue; // where its floor goes
    putOff(person.jobs,
           has ? Job{.kind = Job::Kind::place, .at = at, .material = Tile::torch}
               : Job{.kind = Job::Kind::make, .at = person.at, .material = Tile::torch},
           person.at);
    startOver(person);
    return true;
  }
  return false;
}

void Sim::startDigging(Person& person, Point at) {
  if (lightUp(person)) return;
  const auto& job = person.jobs.front();
  const auto* thing = job.kind == Job::Kind::dig && at == job.at ? world.thingAt(at.x, at.y) : nullptr;
  const auto what = thing != nullptr ? thing->what : world.front(at.x, at.y);
  // Someone hungry doesn't go by the chest first, or they might not get to eat for minutes
  // Nor does a builder far from it, who would only pick up again what they put down to make room
  const bool lets = job.kind == Job::Kind::unload || job.cannotWait() || buildsFar(person);
  // Or some of the harvest would be left lying there
  const auto gives = what == Tile::grain ? harvest : 1;
  if (!kept(what) || person.carried.roomFor(givenBy(what)) >= gives || lets) {
    if (kind(what).rock && person.carried.tool() == Tool::hands) {
      const bool near = nearBench(person.at);
      if (const auto spot = near ? std::nullopt : spotForBench(person)) {
        putOff(person.jobs, {.kind = Job::Kind::craft, .at = *spot}, person.at);
        startOver(person);
        return;
      }
      if (person.carried.canMake(near)) {
        begin(person, Person::Doing::crafting, person.at, crafting);
        return;
      }
      // Only when digging is what they're there to do. On the way somewhere they manage by hand.
      const bool working =
          (job.part == Job::Part::work || job.part == Job::Part::step || job.finds()) && job.digs();
      if (working && person.carried.best(near || person.carried.has(Tile::bench)) !=
                         Tool::hands) { // there's no slot for it
        goUnload(person);
        return;
      }
      if (working && person.carried.count(Tile::trunk) < woodInTool && wantsWood(person)) {
        person.nextWood = ticks + betweenWood;
        if (const auto tree = nearestTree(person.at)) {
          const bool some = hoard.count(Tile::trunk) >= woodInTool;
          putOff(person.jobs,
                 some ? Job{.kind = Job::Kind::unload, .at = home}
                      : Job{.kind = Job::Kind::gather, .at = *tree},
                 person.at);
          startOver(person);
          return;
        }
      }
    }
    begin(person, Person::Doing::digging, at, ticksToDig(what, person.carried.tool()));
    return;
  }
  goUnload(person);
}

bool Sim::buildsFar(const Person& person) const {
  return std::abs(person.at.x - home.x) > lookAround && std::ranges::any_of(person.jobs, [](const Job& job) {
           return job.isRoom() || job.isSite() || job.isField();
         });
}

bool Sim::shed(Person& person) {
  const auto before = person.carried.total();
  for (std::size_t i = 0; i < kinds.size(); ++i) {
    const auto what = static_cast<Tile>(i);
    const bool some = what == Tile::earth || what == Tile::ladder;
    if (!some && !core::kind(what).rock) continue;
    const auto has = person.carried.count(what);
    const auto leaves = has - (some ? std::min(has, mostInSlot) : 0);
    if (leaves == 0) continue;
    person.carried.remove(what, leaves);
    world.let(person.at.x, person.at.y, what, leaves);
  }
  return person.carried.total() < before;
}

void Sim::goUnload(Person& person) const {
  putOff(person.jobs, {.kind = Job::Kind::unload, .at = home}, person.at);
  startOver(person);
}

/** Starts on whatever is next. It looks for a way at most once, so that a tick can't take long. */
void Sim::choose(Person& person, std::uint32_t number) {
  using Doing = Person::Doing;
  if (!stands(world, person.at)) {
    const Point below{person.at.x, person.at.y + 1};
    // Up a wall they go on to the top, whatever else comes up, or they'd fall
    if (!person.path.empty() && climbsOn(world, person.at, person.path.back())) {
      const auto next = person.path.back();
      person.path.pop_back();
      begin(person, Doing::moving, next.at, next.how == How::scale ? scaling : walking);
      return;
    }
    if (!person.path.empty() && person.path.back().how == How::fall) {
      person.path.pop_back();
    } else {
      person.path.clear(); // it wasn't meant to go this way
    }
    begin(person, Doing::moving, below, falling);
    return;
  }
  attend(person, number);
  if (person.jobs.empty()) tidyWay(person, number);
  if (person.jobs.empty()) beIdle(person, number);
  while (!person.jobs.empty()) {
    if (const auto need = needFor(person.jobs.front().kind)) {
      if (!meet(person)) {
        const auto& way = core::kind(*need).ways[person.jobs.front().way];
        const bool had = person.levels.of(*need, ticks) < core::kind(*need).presses;
        drop(person);
        if (had && way.usedUp && way.isPlace()) stockUp(person, number); // while they're where there's some
        attend(person, number); // to look further, or for what else presses by now
        continue;
      }
      if (person.doing != Doing::nothing) return;
    }
    if (person.jobs.front().isGoal()) {
      const auto next = nextStep(person, number);
      if (next.what == Next::What::wait) return;
      if (next.what == Next::What::step) {
        person.jobs.push_front(next.step);
        note(next.step, number);
      } else if (next.what == Next::What::done) {
        const bool brings = person.jobs.front().reaped && person.carried.has(Tile::grain);
        if (brings) {
          person.jobs.front() = {.kind = Job::Kind::unload, .at = home};
          startOver(person);
        } else {
          drop(person);
        }
      } else {
        giveUpGoal(person.jobs);
        const auto& goal = person.jobs.front();
        person.gaveUp = {.tick = ticks, .goal = goal.kind, .at = goal.corner, .lacks = next.lacks};
        for (const auto which : goalsNear(goal)) {
          auto& each = shared[which];
          if (each.goal.isSame(goal)) each.from = ticks + tryAgain;
        }
        // And on what they'd have got to through it
        std::erase_if(person.jobs, [&, given = goal](const Job& job) {
          const auto* below = job.isUnderway() ? partBefore(job) : nullptr;
          while (below != nullptr && !below->goal.isSame(given)) below = partBefore(below->goal);
          return below != nullptr;
        });
        startOver(person);
      }
      continue;
    }
    if (person.jobs.front().kind == Job::Kind::craft) {
      if (craft(person, number)) return;
      drop(person);
      continue;
    }
    if (person.jobs.front().kind == Job::Kind::make) {
      if (person.carried.canMake(*recipeFor(person.jobs.front().material))) {
        begin(person, Doing::crafting, person.at, crafting);
        return;
      }
      drop(person);
      continue;
    }
    if (auto& job = person.jobs.front(); job.finds()) {
      const bool enough = person.carried.count(job.material) >= std::max(job.left, fewestToGather);
      if (enough && job.part == Job::Part::step) {
        drop(person);
        continue;
      }
      if (enough) {
        goUnload(person);
      } else if (!seek(person)) {
        if (person.role == Role::miner && job.part == Job::Part::work) {
          const Job unload{.kind = Job::Kind::unload, .at = home};
          person.jobs.front() = unload;
          startOver(person);
          continue;
        }
        giveUp(person);
        continue;
      }
    }
    const bool gathers = person.jobs.front().kind == Job::Kind::gather && !person.jobs.front().finds();
    if (gathers && wantsBench(person) && person.carried.count(Tile::trunk) >= woodForBench) {
      begin(person, Doing::crafting, person.at, crafting); // now, as a bench takes less room than the wood
      return;
    }
    if (gathers && !findTree(person)) {
      drop(person);
      stockUp(person, number); // as there may be a slot for it only now, with a bench made of the wood
      continue;
    }
    const auto& job = person.jobs.front();
    const auto kind = job.kind;
    const auto [target, hole, hopeless] = aim(person);
    const auto material = kind == Job::Kind::wall ? Tile::air : job.material; // which is never in the way
    const bool digs = job.digs() && !hole;
    const auto digging = [this](Point at) { return digsIn(at); };
    bool pointless = person.at == target;
    if (digs) pointless = workAt(job, target) == 0;
    // Clearing leaves the ladders, which may be the way out. An order to dig one takes it down.
    if (kind == Job::Kind::clear) pointless |= climbs(world, target);
    if (hole) pointless = false;
    pointless |= hopeless;
    if (kind == Job::Kind::walk) pointless |= core::kind(world.front(target.x, target.y)).solid;
    if (job.places()) pointless = !canPlace(person, job);
    if (kind == Job::Kind::fetch) {
      const bool none = hoard.count(material) == 0;
      const bool waits = job.part == Job::Part::step && core::kind(material).rock;
      pointless = (none && !waits) || !person.carried.hasRoom(material);
      if (!pointless && reaches(world, person.at, target)) {
        if (none) {
          person.path.clear();
          // Unless others have finished it without them
          if (ticks % ticksPerSecond != 0 || !achieved(person.jobs[1])) return;
        }
        hoard.giveTo(person.carried, material, std::min(job.left, mostInSlot));
        pointless = true;
      }
    }
    if (kind == Job::Kind::pick) {
      const auto isHere = [&](Tile what) { return world.lying(target.x, target.y, what) > 0; };
      const auto here =
          material != Tile::air ? isHere(material) : std::ranges::any_of(kinds, [&](const Kind& each) {
            return isHere(static_cast<Tile>(&each - kinds.data()));
          });
      pointless = !here;
      if (!pointless && reaches(world, person.at, target)) {
        const auto before = person.carried.total();
        // Not what others are on their way to
        const auto spare = [&](std::uint32_t most) {
          const auto others = othersAt(target, number);
          const auto lies = world.lying(target.x, target.y, material);
          return std::min(most, lies - std::min(lies, others));
        };
        const bool packs = job.part == Job::Part::need;
        takeUp(person, number, target, material, packs ? spare(job.left) : job.left);
        const auto got = person.carried.total() - before;
        if (packs && got > 0 && got < job.left && person.carried.hasRoom(material)) {
          if (const auto more = nearestToPack(person, number, material)) {
            person.jobs.front().left -= got;
            person.jobs.front().at = *more;
            startOver(person);
            continue;
          }
        }
        if (person.carried.total() == before && job.part == Job::Part::work) { // there's no room for any
          goUnload(person);
          return;
        }
        pointless = true;
      }
    }
    // Out of sight of the chest, whoever builds leaves what they don't need where they are, and carries on
    if (kind == Job::Kind::unload && job.part != Job::Part::work && buildsFar(person) && shed(person)) {
      next(person);
      continue;
    }
    if (kind == Job::Kind::unload) {
      // They may build with the last of what they carry on the way, and shouldn't be left there
      pointless = person.carried.stacks().empty() && !person.making;
      if (!pointless && reaches(world, person.at, target)) {
        unload(person, number);
        const bool needed = person.jobs.front().part == Job::Part::need;
        // Whoever has something to build leaves it to others, and so does a farmer. A miner chooses when
        // they're done, so that they go by the mine.
        const bool leaves = person.role == Role::miner || person.role == Role::farmer ||
                            std::ranges::any_of(person.jobs, &Job::isGoal);
        if (const auto what = leaves ? std::nullopt : wanted()) {
          person.jobs.front() = {.kind = Job::Kind::gather,
                                 .at = home,
                                 .material = *what,
                                 .part = person.jobs.front().part,
                                 .left = mostInSlot};
          note(person.jobs.front(), number);
          startOver(person);
          continue;
        }
        if (needed && wantsBench(person) && person.carried.count(Tile::trunk) >= woodForBench) {
          person.jobs.front() = {.kind = Job::Kind::gather, .at = person.at, .part = Job::Part::need};
          startOver(person);
          continue;
        }
        // While they're up here
        if (const auto tree = needed && wantsWood(person) ? nearestTree(person.at) : std::nullopt) {
          person.nextWood = ticks + betweenWood;
          person.jobs.front() = {.kind = Job::Kind::gather, .at = *tree, .part = Job::Part::need};
          hoard.giveTo(person.carried, Tile::fruit, fruitToTake); // to plant where it was
          startOver(person);
          continue;
        }
        next(person);
        packUp(person, number); // while they're up here
        attend(person, number, When::passing);
        continue;
      }
    }
    if (pointless) { // or done
      next(person);
      continue;
    }
    if (hole ? floorsFrom(world, person.at, target)
             : job.places() && placesFrom(world, person.at, target, material)) {
      person.path.clear();
      if (hole && digging(target) > 0) {
        startDigging(person, target); // the trunk of a tree
      } else if ((!hole && !core::kind(material).solid) ||
                 !taken(target, number)) { // nobody is in the way of a ladder
        begin(person, Doing::placing, target, placing);
      } else if (++person.waited > politeness) {
        giveUp(person);
      }
      return;
    }
    if (digs && reaches(world, person.at, target)) {
      person.path.clear();
      startDigging(person, target);
      return;
    }
    if (digs && person.path.empty()) {
      const auto corner = closedCorner(world, person.at, target);
      if (corner && digging(*corner) > 0) {
        startDigging(person, *corner);
        return;
      }
    }
    // The way may have changed since it was found
    bool good = false;
    if (!person.path.empty()) {
      const auto next = person.path.back();
      const auto block = person.making ? inTheWay(world, person.at, next) : std::nullopt;
      if (next.how == How::scale) {
        good = climbsOn(world, person.at, next);
      } else if (block) {
        // A step up needs something to climb onto
        good = digging(*block) > 0 && (next.how != How::up || blocked(world, {next.at.x, person.at.y}));
      } else if (const auto needed = missing(person)) {
        good = canBuild(person, number, needed->at, needed->what);
      } else {
        good = std::ranges::contains(moves(world, person.at), next.at, &Step::at);
      }
    }
    if (!good) {
      auto path = look(person, number);
      if (!path) { // give up on it, and see to the next one next tick
        giveUp(person);
        return;
      }
      person.path = std::move(*path);
    }
    const auto next = person.path.back();
    if (const auto block = person.making ? inTheWay(world, person.at, next) : std::nullopt) {
      startDigging(person, *block);
      return;
    }
    if (const auto needed = missing(person)) {
      if (!core::kind(needed->what).solid || !passThrough(needed->at, number))
        begin(person, Doing::placing, needed->at, placing);
      return;
    }
    person.path.pop_back();
    begin(person, Doing::moving, next.at,
          next.how == How::fall    ? falling
          : next.how == How::scale ? scaling
                                   : walking);
    return;
  }
}

void Sim::begin(Person& person, Person::Doing doing, Point to, std::uint32_t lasting) {
  if (doing == Person::Doing::digging || doing == Person::Doing::placing ||
      doing == Person::Doing::crafting) {
    // Not on making a way, as nobody lights those
    const bool works =
        doing == Person::Doing::crafting || (!person.jobs.empty() && person.jobs.front().at == to);
    const auto dark = works && !isLit(world, person.at) ? darkness : 0;
    lasting += (lasting * (person.levels.slower(ticks) + dark) + 50) / 100;
  }
  person.doing = doing;
  person.to = to;
  person.start = ticks;
  person.end = ticks + lasting;
}

std::uint64_t Sim::hash() const {
  Hash hash;
  Put put(hash);
  put(world.hash());
  fields(put);
  return hash.value();
}

}
