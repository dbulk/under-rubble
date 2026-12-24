#include "sim.hpp"

#include "generate.hpp"
#include "hash.hpp"

#include <algorithm>
#include <utility>

namespace core {

namespace {

constexpr std::uint32_t walking = 3; // ticks a tile
constexpr std::uint32_t falling = 1;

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
  if (order.tick <= ticks) return false;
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
    choose(person);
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
  case Order::Kind::stop:
    person.jobs.clear();
    person.path.clear();
    if (person.doing == Person::Doing::digging) person.doing = Person::Doing::nothing;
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
      person.jobs.pop_front();
      person.path.clear();
    }
  } else {
    const auto dug = world.front(person.to.x, person.to.y);
    if (core::kind(dug).digging > 0) person.carried.add(dug, 1); // unless someone else got it first
    world.set(person.to.x, person.to.y, Tile::air, number);
    person.jobs.pop_front();
  }
  person.doing = Person::Doing::nothing;
}

/** Starts on whatever is next. It looks for a way at most once, so that a tick can't take long. */
void Sim::choose(Person& person) {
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
    const auto [kind, target] = person.jobs.front();
    const bool digs = kind == Job::Kind::dig;
    const auto tile = digs ? world.front(target.x, target.y) : Tile::air;
    const auto ticksToDig = core::kind(tile).digging;
    const auto chest = kind == Job::Kind::unload ? chests.find(target) : chests.end();
    bool pointless = person.at == target;
    if (digs) pointless = ticksToDig == 0 || !person.carried.hasRoom(tile);
    if (kind == Job::Kind::unload) {
      pointless = chest == chests.end() || person.carried.stacks().empty();
      if (!pointless && reaches(world, person.at, target)) {
        person.carried.moveTo(chest->second);
        pointless = true;
      }
    }
    if (pointless) { // or done
      person.jobs.pop_front();
      person.path.clear();
      continue;
    }
    if (digs && reaches(world, person.at, target)) {
      person.path.clear();
      begin(person, Doing::digging, target, ticksToDig);
      return;
    }
    // The way may have changed since it was found
    if (person.path.empty() || !std::ranges::contains(moves(world, person.at), person.path.back())) {
      auto path = search.find(world, person.at, target, [&](Point at) {
        return kind == Job::Kind::walk ? at == target : stands(world, at) && reaches(world, at, target);
      });
      if (!path) { // give up on it, and see to the next one next tick
        person.jobs.pop_front();
        person.path.clear();
        return;
      }
      person.path = std::move(*path);
    }
    const auto next = person.path.back();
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
    }
    hash.add(static_cast<std::uint32_t>(person.path.size()));
    for (const auto step : person.path) add(hash, step);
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
  }
  return hash.value();
}

}
