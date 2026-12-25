#include "sim.hpp"

#include "generate.hpp"
#include "hash.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <utility>

namespace core {

namespace {

// Looks without getting closer, before giving up on making a way. Around the chest everyone digs through
// everyone else's ways, and getting home matters more than any one tile.
constexpr std::uint32_t patience = 6;
constexpr std::uint32_t wandering = 2; // and before they stop trying ways around, which can go back and forth
constexpr std::uint32_t patienceHome = 30;
constexpr std::uint32_t politeness = 2 * ticksPerSecond; // ticks to wait for someone in the way

/** What they carry that can be stood on */
std::uint32_t tilesToPlace(const Person& person) {
  std::uint32_t sum = 0;
  for (const auto& stack : person.carried.stacks()) sum += kind(stack.what).solid ? stack.count : 0;
  return sum;
}

/** What they'd miss least of that, which is whatever is quickest to dig, or air if they have none */
Tile leastMissed(const Person& person) {
  auto least = Tile::air;
  for (const auto& stack : person.carried.stacks()) {
    if (!kind(stack.what).solid) continue;
    const auto rank = [](Tile tile) { return std::pair(kind(tile).digging, tile); };
    if (least == Tile::air || rank(stack.what) < rank(least)) least = stack.what;
  }
  return least;
}

/** Whether someone here is in the right spot to place a tile. They can do it where they stand, and end up on
 * top of it, which is the way to fill a deep hole, or to get out of one. */
bool placesFrom(World& world, Point from, Point target, Tile what) {
  if (!stands(world, from)) return false;
  if (from != target) return reaches(world, from, target);
  return !kind(what).solid || !blocked(world, {from.x, from.y - 1});
}

/** Whether someone standing here is in the right spot to fill a hole in the floor. They do it from above, or
 * in the hole itself, and come up with it, so that they don't end up under the floor. */
bool floorsFrom(World& world, Point from, Point hole) {
  return from == hole || (from.y < hole.y && reaches(world, from, hole));
}

/** Forgets their way, and how it was going */
void startOver(Person& person) {
  person.path.clear();
  person.making = false;
  person.closest = UINT32_MAX;
  person.tries = 0;
  person.waited = 0;
}

/** Done with their first job, or it can't be done */
void drop(Person& person) {
  person.jobs.pop_front();
  startOver(person);
}

void add(Hash& hash, Point point) {
  hash.add(point.x);
  hash.add(point.y);
}

void add(Hash& hash, const Inventory& inventory) {
  hash.add(inventory.size());
  hash.add(static_cast<std::uint32_t>(inventory.stacks().size()));
  for (const auto& stack : inventory.stacks()) {
    hash.add(stack.what);
    hash.add(stack.count);
  }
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

bool inOrder(const std::deque<Job>& jobs) {
  auto before = Job::Part::work;
  for (const auto& job : jobs) {
    // One way back can't follow another, as what was put off is between them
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
  presence.enter(1, first.at);
  people.push_back(std::move(first));
}

bool Sim::order(const Order& order) {
  const auto which = static_cast<std::size_t>(order.kind);
  if (order.tick <= ticks || which >= orderKinds.size()) return false;
  if (static_cast<std::size_t>(order.material) >= kinds.size()) return false;
  if (orderKinds.at(which).material && order.material == Tile::air) return false;
  if (orderKinds.at(which).size) {
    const auto [wide, tall] = order.size;
    if (wide < 1 || wide > longestSide || tall < 1 || tall > longestSide) return false;
    // So that sums with it can't overflow
    if (!World::holds(World::placeOf(order.at.x, order.at.y))) return false;
  }
  orders.emplace(order.tick, order);
  return true;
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
    if (person.doing != Person::Doing::nothing) {
      if (person.end > ticks) continue;
      finish(person, number);
    }
    choose(person, number);
  }
}

void Sim::obey(const Order& order) {
  if (order.kind == Order::Kind::join) {
    const auto [x, y] = order.at;
    if (!World::holds(World::placeOf(x, y)) || kind(world.front(x, y)).solid) return;
    Person joining;
    joining.at = joining.to = order.at;
    people.push_back(std::move(joining));
    presence.enter(static_cast<std::uint32_t>(people.size()), order.at);
    return;
  }
  if (person(order.person) == nullptr) return;
  auto& person = people[order.person - 1];
  switch (order.kind) {
  case Order::Kind::walk: person.jobs.push_back({Job::Kind::walk, order.at}); break;
  case Order::Kind::dig: person.jobs.push_back({Job::Kind::dig, order.at}); break;
  case Order::Kind::unload: person.jobs.push_back({Job::Kind::unload, home}); break;
  case Order::Kind::place: person.jobs.push_back({Job::Kind::place, order.at, order.material}); break;
  case Order::Kind::clear: {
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
  case Order::Kind::stop:
    person.jobs.clear();
    startOver(person);
    if (person.doing != Person::Doing::moving) person.doing = Person::Doing::nothing;
    break;
  case Order::Kind::join: break; // seen to above
  }
}

void Sim::finish(Person& person, std::uint32_t number) {
  if (person.doing == Person::Doing::moving) {
    presence.move(number, person.at, person.to);
    person.at = person.to;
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
    const bool climbing = !person.path.empty() && person.path.back().how == How::ladder;
    const auto material = ordered ? job.material : climbing ? Tile::ladder : leastMissed(person);
    const bool solid = core::kind(material).solid; // or nobody is in the way
    if (ordered ? canPlace(person, job) && placesFrom(world, person.at, at, material) &&
                      !(solid && taken(at, number))
                : canBuild(person, number, at, material) && !(solid && passThrough(at, number))) {
      person.carried.remove(material);
      world.set(at.x, at.y, material, number);
      if (!ordered && solid) {
        for (auto& each : person.jobs) {
          if (each.cleared(at)) each.restart();
        }
      }
      if (person.at == at && solid) lift(at, number);
      if (ordered) {
        drop(person);
      } else if (!person.path.empty() && person.path.back().how == How::rise) { // which that was
        person.path.pop_back();
      }
    }
  } else {
    const auto dug = world.front(person.to.x, person.to.y);
    const bool hadNone = tilesToPlace(person) == 0;
    if (core::kind(dug).digging > 0)
      person.carried.add(dug, 1); // if there's room, and nobody else got it first
    world.set(person.to.x, person.to.y, Tile::air, number);
    const auto& job = person.jobs.front();
    if (job.digs() && person.to == job.at) { // and not just something in the way
      if (holeUnder(job)) {
        startOver(person); // and see to that before the next one
      } else {
        next(person);
      }
    } else if (hadNone && holeUnder(job)) {
      startOver(person); // as now they've something to fill it with
    }
  }
  person.doing = Person::Doing::nothing;
}

void Sim::unload(Person& person) {
  const auto then = std::ranges::find(person.jobs, Job::Part::work, &Job::part);
  const bool needed = person.jobs.front().part == Job::Part::need;
  const bool clearing = needed && then != person.jobs.end() && then->kind == Job::Kind::clear;
  const auto tile = clearing ? leastMissed(person) : Tile::air;
  const auto tiles = tile == Tile::air ? 0 : std::min(person.carried.count(tile), mostInSlot);
  // Never so many that there's no room to dig
  const auto most = person.carried.size() / 2 * mostInSlot;
  const auto ladders = needed ? std::min(person.carried.count(Tile::ladder), most) : 0;
  for (std::uint32_t i = 0; i < tiles; ++i) person.carried.remove(tile);
  for (std::uint32_t i = 0; i < ladders; ++i) person.carried.remove(Tile::ladder);
  hoard.takeAll(person.carried);
  person.carried.add(tile, tiles);
  person.carried.add(Tile::ladder, ladders);
}

bool Sim::canPlace(const Person& person, const Job& job) {
  const auto [x, y] = job.at;
  if (!person.carried.has(job.material) || world.front(x, y) != Tile::air || job.at == home) return false;
  // A ladder can carry on from another
  if (job.material == Tile::ladder && (climbs(world, {x, y - 1}) || climbs(world, {x, y + 1}))) return true;
  return std::ranges::any_of(std::to_array<Point>({{x, y + 1}, {x - 1, y}, {x + 1, y}, {x, y - 1}}),
                             [&](Point side) { return core::kind(world.front(side.x, side.y)).solid; });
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
  if (person.jobs.front().part != Job::Part::need) {
    next(person);
    return;
  }
  giveUpNeed(person.jobs);
  startOver(person);
}

std::optional<Point> Sim::holeUnder(const Job& job) {
  if (job.kind != Job::Kind::clear) return std::nullopt;
  const auto [x, y] = job.at;
  const Point under{x, y + 1};
  if (job.clears(under) || under == home) return std::nullopt;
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
        if (!there.solid || there.digging == 0 || job.clears({x, y})) continue;
        if (!nearest || stepsLeft(job.at, {x, y}) < stepsLeft(job.at, *nearest)) nearest = Point{x, y};
      }
    }
  }
  return {.at = nearest.value_or(*hole), .hopeless = !nearest};
}

bool Sim::fills(Point at) {
  const auto there = world.front(at.x, at.y);
  return (there == Tile::air || core::kind(there).solid) && at != home;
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

std::optional<std::vector<Step>> Sim::look(Person& person, std::uint32_t number) {
  const auto& job = person.jobs.front();
  const auto kind = job.kind;
  const auto [target, hole, hopeless] = aim(person);
  const auto material = job.material;
  const bool digs = job.digs();
  if (!digs) {
    auto open = search.find(world, person.at, target, [&](Point at) {
      if (kind == Job::Kind::place) return placesFrom(world, at, target, material);
      return kind == Job::Kind::walk ? at == target : stands(world, at) && reaches(world, at, target);
    });
    person.making = false;
    if (open || kind == Job::Kind::place) return open;
  }
  person.making = true;
  const auto left = stepsLeft(person.at, target);
  if (left < person.closest) {
    person.closest = left;
    person.tries = 0;
  } else if (++person.tries > (kind == Job::Kind::unload ? patienceHome : patience)) {
    return std::nullopt;
  }
  const auto digging = [&](Point at) {
    // The floor of where they're going has to be there when they arrive
    const bool floor = !digs && at == Point{target.x, target.y + 1};
    // And they leave the floor of a room alone once they're done with it
    const bool done = std::ranges::any_of(person.jobs, [at](const Job& each) { return each.floored(at); });
    return floor || done ? 0 : core::kind(world.front(at.x, at.y)).digging;
  };
  const auto willDo = [&](Point at) {
    if (hole) return floorsFrom(world, at, target);
    if (at == target) return true;
    if (kind == Job::Kind::walk) return false;
    if (reaches(world, at, target)) return true;
    const auto corner = digs ? closedCorner(world, at, target) : std::nullopt;
    return corner && digging(*corner) > 0;
  };
  // Not in the part of a room they've cleared, even on the way to the chest and back. What they place further
  // down they'll come to later. If there's no other way home they do, and clear it again after. And not where
  // someone else is, if it's near. From further away they may be gone by the time it matters.
  const auto free = [&](Point at) {
    const bool stuck = kind == Job::Kind::unload && person.tries >= wandering;
    if (!stuck && std::ranges::any_of(person.jobs, [at](const Job& each) { return each.cleared(at); }))
      return false;
    return fills(at) && (std::abs(at.x - person.at.x) > 1 || !stayIn(at, number));
  };
  return search.ahead(world, person.at, target, person.sight,
                      {.digging = digging,
                       .fills = free,
                       .tiles = tilesToPlace(person),
                       .ladders = person.carried.count(Tile::ladder),
                       .hangs = [this](Point at) { return fills(at); },
                       .willDo = willDo,
                       .within = person.tries < wandering ? UINT32_MAX : person.closest,
                       .passing = !hole});
}

void Sim::startDigging(Person& person, Point at) {
  const auto what = world.front(at.x, at.y);
  if (person.carried.hasRoom(what) || person.jobs.front().kind == Job::Kind::unload) {
    begin(person, Person::Doing::digging, at, kind(what).digging);
    return;
  }
  // They set off next tick
  putOff(person.jobs, {.kind = Job::Kind::unload, .at = home}, person.at);
  startOver(person);
}

/** Starts on whatever is next. It looks for a way at most once, so that a tick can't take long. */
void Sim::choose(Person& person, std::uint32_t number) {
  using Doing = Person::Doing;
  if (!stands(world, person.at)) {
    const Point below{person.at.x, person.at.y + 1};
    if (!person.path.empty() && person.path.back().how == How::fall) {
      person.path.pop_back();
    } else {
      person.path.clear(); // it wasn't meant to go this way
    }
    begin(person, Doing::moving, below, falling);
    return;
  }
  while (!person.jobs.empty()) {
    const auto& job = person.jobs.front();
    const auto kind = job.kind;
    const auto [target, hole, hopeless] = aim(person);
    const auto material = job.material;
    const bool digs = job.digs() && !hole;
    const auto digging = [this](Point at) { return core::kind(world.front(at.x, at.y)).digging; };
    bool pointless = person.at == target;
    if (digs) pointless = digging(target) == 0;
    // Clearing leaves the ladders, which may be the way out. An order to dig one takes it down.
    if (kind == Job::Kind::clear) pointless |= climbs(world, target);
    if (hole) pointless = false;
    pointless |= hopeless;
    if (kind == Job::Kind::walk) pointless |= core::kind(world.front(target.x, target.y)).solid;
    if (kind == Job::Kind::place) pointless = !canPlace(person, job);
    if (kind == Job::Kind::unload) {
      // They may build with the last of what they carry on the way, and shouldn't be left there
      pointless = person.carried.stacks().empty() && !person.making;
      if (!pointless && reaches(world, person.at, target)) {
        unload(person);
        pointless = true;
      }
    }
    if (pointless) { // or done
      next(person);
      continue;
    }
    if (hole ? floorsFrom(world, person.at, target)
             : kind == Job::Kind::place && placesFrom(world, person.at, target, material)) {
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
      if (block) {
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
    begin(person, Doing::moving, next.at, next.how == How::fall ? falling : walking);
    return;
  }
}

void Sim::begin(Person& person, Person::Doing doing, Point to, std::uint32_t lasting) const {
  person.doing = doing;
  person.to = to;
  person.start = ticks;
  person.end = ticks + lasting;
}

std::uint64_t Sim::hash() const {
  Hash hash;
  hash.add(ticks);
  hash.add(world.hash());
  for (const auto& person : people) {
    add(hash, person.at);
    hash.add(person.doing);
    if (person.doing != Person::Doing::nothing) { // what's left over from before makes no difference
      add(hash, person.to);
      hash.add(person.start);
      hash.add(person.end);
    }
    hash.add(static_cast<std::uint32_t>(person.jobs.size()));
    for (const auto& job : person.jobs) {
      hash.add(job.kind);
      add(hash, job.at);
      hash.add(job.material);
      hash.add(job.part);
      if (job.kind != Job::Kind::clear) continue;
      add(hash, job.corner);
      hash.add(job.size.wide);
      hash.add(job.size.tall);
      hash.add(job.fromRight);
      hash.add(job.again);
    }
    hash.add(static_cast<std::uint32_t>(person.path.size()));
    for (const auto& [at, how] : person.path) {
      add(hash, at);
      hash.add(how);
    }
    hash.add(person.making);
    hash.add(person.closest);
    hash.add(person.tries);
    hash.add(person.waited);
    hash.add(person.sight);
    add(hash, person.carried);
  }
  for (std::size_t what = 0; what < kinds.size(); ++what) hash.add(hoard.count(static_cast<Tile>(what)));
  for (const auto& [tick, order] : orders) {
    hash.add(tick);
    hash.add(order.person);
    hash.add(order.kind);
    add(hash, order.at);
    hash.add(order.material);
    if (!orderKinds.at(static_cast<std::size_t>(order.kind)).size) continue;
    hash.add(order.size.wide);
    hash.add(order.size.tall);
  }
  return hash.value();
}

}
