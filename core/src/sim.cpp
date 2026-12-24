#include "sim.hpp"

#include "generate.hpp"
#include "hash.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace core {

namespace {

constexpr std::uint32_t patience = 6; // looks without getting closer, before giving up on a dig
constexpr std::uint32_t placing = 3;  // ticks
constexpr std::uint32_t politeness = 2 * ticksPerSecond; // ticks to wait for someone in the way

/** How long someone takes to dig a tile, or 0 if they can't or have no room for it */
std::uint32_t takes(const Person& person, Tile what) {
  return person.carried.hasRoom(what) ? kind(what).digging : 0;
}

/** Whether someone here is in the right spot to place a tile. They can do it where they stand, and end up on
 * top of it, which is the way to fill a deep hole, or to get out of one. */
bool placesFrom(World& world, Point from, Point target, Tile what) {
  if (!stands(world, from)) return false;
  if (from != target) return reaches(world, from, target);
  return !kind(what).solid || !kind(world.front(from.x, from.y - 1)).solid;
}

/** Done with their first job, or giving up on it */
void drop(Person& person) {
  person.jobs.pop_front();
  person.path.clear();
  person.closest = UINT32_MAX;
  person.tries = 0;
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

Sim::Sim(std::uint64_t seed) : world(seed) {
  Person first;
  first.at = first.to = {0, surface(seed, 0) - 1};
  presence.enter(1, first.at);
  people.push_back(std::move(first));
}

bool Sim::order(const Order& order) {
  const auto which = static_cast<std::size_t>(order.kind);
  if (order.tick <= ticks || which >= orderKinds.size()) return false;
  if (static_cast<std::size_t>(order.material) >= kinds.size()) return false;
  if (orderKinds.at(which).material && order.material == Tile::air) return false;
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
  if (order.kind == Order::Kind::join || order.kind == Order::Kind::chest) {
    const auto [x, y] = order.at;
    if (!World::holds(World::placeOf(x, y)) || kind(world.front(x, y)).solid) return;
    if (order.kind == Order::Kind::chest) {
      if (chests.try_emplace(order.at, chestSlots).second) presence.put(order.at);
      return;
    }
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
  case Order::Kind::unload: person.jobs.push_back({Job::Kind::unload, order.at}); break;
  case Order::Kind::place: person.jobs.push_back({Job::Kind::place, order.at, order.material}); break;
  case Order::Kind::stop:
    person.jobs.clear();
    person.path.clear();
    person.closest = UINT32_MAX;
    person.tries = 0;
    if (person.doing != Person::Doing::moving) person.doing = Person::Doing::nothing;
    break;
  case Order::Kind::join:
  case Order::Kind::chest: break; // seen to above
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
    if (canPlace(person, job) && placesFrom(world, person.at, job.at, job.material) &&
        !taken(job.at, number)) {
      person.carried.remove(job.material);
      world.set(job.at.x, job.at.y, job.material, number);
      if (person.at == job.at && core::kind(job.material).solid) {
        const Point top{job.at.x, job.at.y - 1};
        presence.move(number, person.at, top);
        person.at = top;
      }
      drop(person);
    }
  } else {
    const auto dug = world.front(person.to.x, person.to.y);
    if (core::kind(dug).digging > 0) person.carried.add(dug, 1); // unless someone else got it first
    world.set(person.to.x, person.to.y, Tile::air, number);
    if (person.to == person.jobs.front().at) { // and not just something in the way
      drop(person);
    }
  }
  person.doing = Person::Doing::nothing;
}

bool Sim::canPlace(const Person& person, const Job& job) {
  const auto [x, y] = job.at;
  if (!person.carried.has(job.material) || world.front(x, y) != Tile::air || chests.contains(job.at))
    return false;
  return std::ranges::any_of(std::to_array<Point>({{x, y + 1}, {x - 1, y}, {x + 1, y}, {x, y - 1}}),
                             [&](Point side) { return core::kind(world.front(side.x, side.y)).solid; });
}

bool Sim::taken(Point at, std::uint32_t besides) const {
  // Someone on their way in is still listed where they came from, which may be the next chunk
  const auto first = World::placeOf(at.x - 1, at.y - 1);
  const auto last = World::placeOf(at.x + 1, at.y + 1);
  for (auto y = first.y; y <= last.y; ++y) {
    for (auto x = first.x; x <= last.x; ++x) {
      for (const auto number : presence.in({x, y}).people) {
        const auto& other = people[number - 1];
        if (number == besides) continue;
        if (other.at == at || (other.doing == Person::Doing::moving && other.to == at)) return true;
      }
    }
  }
  return false;
}

std::optional<std::vector<Point>> Sim::look(Person& person) {
  const auto [kind, target, material] = person.jobs.front();
  if (kind != Job::Kind::dig) {
    return search.find(world, person.at, target, [&](Point at) {
      if (kind == Job::Kind::place) return placesFrom(world, at, target, material);
      return kind == Job::Kind::walk ? at == target : stands(world, at) && reaches(world, at, target);
    });
  }
  const auto left = stepsLeft(person.at, target);
  if (left < person.closest) {
    person.closest = left;
    person.tries = 0;
  } else if (++person.tries > patience) {
    return std::nullopt;
  }
  return search.ahead(world, person.at, target, person.sight, [&](Tile what) { return takes(person, what); });
}

/** Starts on whatever is next. It looks for a way at most once, so that a tick can't take long. */
void Sim::choose(Person& person, std::uint32_t number) {
  using Doing = Person::Doing;
  if (!stands(world, person.at)) {
    const Point below{person.at.x, person.at.y + 1};
    if (!person.path.empty() && person.path.back() == below) {
      person.path.pop_back();
    } else {
      person.path.clear(); // it wasn't meant to go this way
    }
    begin(person, Doing::moving, below, falling);
    return;
  }
  while (!person.jobs.empty()) {
    const auto [kind, target, material] = person.jobs.front();
    const bool digs = kind == Job::Kind::dig;
    const auto tile = digs ? world.front(target.x, target.y) : Tile::air;
    const auto ticksToDig = core::kind(tile).digging;
    const auto chest = kind == Job::Kind::unload ? chests.find(target) : chests.end();
    bool pointless = person.at == target;
    if (digs) pointless = ticksToDig == 0 || !person.carried.hasRoom(tile);
    if (kind == Job::Kind::place) pointless = !canPlace(person, person.jobs.front());
    if (kind == Job::Kind::unload) {
      pointless = chest == chests.end() || person.carried.stacks().empty();
      if (!pointless && reaches(world, person.at, target)) {
        person.carried.moveTo(chest->second);
        pointless = true;
      }
    }
    if (pointless) { // or done
      drop(person);
      continue;
    }
    if (kind == Job::Kind::place && placesFrom(world, person.at, target, material)) {
      person.path.clear();
      if (!taken(target, number)) {
        begin(person, Doing::placing, target, placing);
      } else if (++person.tries > politeness) {
        drop(person);
      }
      return;
    }
    if (digs && reaches(world, person.at, target)) {
      person.path.clear();
      begin(person, Doing::digging, target, ticksToDig);
      return;
    }
    const auto digging = [&](Tile what) { return takes(person, what); };
    if (digs && person.path.empty()) {
      const auto corner = closedCorner(world, person.at, target);
      if (corner && digging(world.front(corner->x, corner->y)) > 0) {
        begin(person, Doing::digging, *corner, digging(world.front(corner->x, corner->y)));
        return;
      }
    }
    // The way may have changed since it was found
    bool good = false;
    if (!person.path.empty()) {
      const auto next = person.path.back();
      const auto block = digs ? inTheWay(world, person.at, next) : std::nullopt;
      if (block) {
        const bool climbs = next.y < person.at.y; // which needs something to climb onto
        good = digging(world.front(block->x, block->y)) > 0 &&
               (!climbs || core::kind(world.front(next.x, person.at.y)).solid);
      } else {
        good = std::ranges::contains(moves(world, person.at), next);
      }
    }
    if (!good) {
      auto path = look(person);
      if (!path) { // give up on it, and see to the next one next tick
        drop(person);
        return;
      }
      person.path = std::move(*path);
    }
    const auto next = person.path.back();
    if (const auto block = digs ? inTheWay(world, person.at, next) : std::nullopt) {
      begin(person, Doing::digging, *block, digging(world.front(block->x, block->y)));
      return;
    }
    person.path.pop_back();
    begin(person, Doing::moving, next, walking);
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
    }
    hash.add(static_cast<std::uint32_t>(person.path.size()));
    for (const auto step : person.path) add(hash, step);
    hash.add(person.closest);
    hash.add(person.tries);
    hash.add(person.sight);
    add(hash, person.carried);
  }
  for (const auto& [at, held] : chests) {
    add(hash, at);
    add(hash, held);
  }
  for (const auto& [tick, order] : orders) {
    hash.add(tick);
    hash.add(order.person);
    hash.add(order.kind);
    add(hash, order.at);
    hash.add(order.material);
  }
  return hash.value();
}

}
