// What a save is made of, but for what's in each thing, which its own fields() says. Raise saveVersion
// whenever any of it changes.
//
// It starts with a mark, the two versions, the seed and the tick, then has the people, what's in the
// chest, the orders waiting, what's planted and where fruit grows, the society's goals, how many chunks
// changed and each of those, and ends with a checksum of everything before it. One in parts is the same, cut
// before each chunk, without the checksum.
#include "bytes.hpp"
#include "fields.hpp"
#include "generate.hpp"
#include "goals.hpp"
#include "hash.hpp"
#include "sim.hpp"

#include <algorithm>
#include <cstdlib>
#include <tuple>
#include <utility>

namespace core {

namespace {

constexpr std::uint32_t mark = 0x4C425552; // "RUBL"

std::uint64_t checksum(std::span<const std::uint8_t> bytes) {
  Hash hash;
  for (const auto byte : bytes) hash.add(byte);
  return hash.value();
}

// What's loaded has to be something that could happen, as the rules count on it

/** Whether a goal has a way in, and each of them is where one can be, and there once */
bool possibleOpenings(const Job& goal) {
  if (goal.isField() || goal.isSite()) return goal.openings.empty();
  const auto [left, top] = goal.corner;
  const auto [wide, tall] = goal.size;
  if (goal.isWay()) {
    if (goal.openings.size() != 1 || goal.openings.front().what != Tile::air) return false;
    const auto [x, y] = goal.openings.front().at;
    const bool beside = (x == left - 1 || x == left + wide) && y >= top - 1 && y <= top + tall;
    const bool steps = goal.kind == Job::Kind::steps;
    if (goal.kind == Job::Kind::shaft) return wide == 1 && x == left && y == top - 1;
    return beside && (steps ? tall == wide + 2 && (y == top + 1 || y == top + tall) : y == top + tall - 1);
  }
  return !goal.openings.empty() && std::ranges::all_of(goal.openings, [&](const Opening& each) {
    const auto [x, y] = each.at;
    if (std::ranges::count(goal.openings, each) != 1) return false;
    if (each.what == Tile::door) return (x == left - 1 || x == left + wide) && y == top + tall - 1;
    return each.what == Tile::hatch && x >= left && x < left + wide && (y == top - 1 || y == top + tall);
  });
}

bool possible(const Job& job) {
  using Kind = Job::Kind;
  const bool takes =
      job.places() || job.kind == Kind::make || job.kind == Kind::fetch || job.isGoal() || job.finds();
  if (job.kind != Kind::pick && takes != (job.material != Tile::air)) return false;
  if (job.kind == Kind::make && recipeFor(job.material) == nullptr) return false;
  if (job.part == Job::Part::back && job.kind != Kind::walk) return false;
  if (const auto need = needFor(job.kind))
    return job.way < kind(*need).ways.size() && (job.part == Job::Part::need || job.part == Job::Part::work);
  if (job.kind == Kind::craft && job.part != Job::Part::need) return false;
  if (job.finds()) return job.material == Tile::trunk || inGround(job.material);
  if (job.kind == Kind::gather && job.part != Job::Part::need && job.part != Job::Part::step) return false;
  if (job.kind != Kind::clear && !job.isGoal()) return true;
  // The order of these matters, as sums with a corner out of reach could overflow
  const auto [wide, tall] = job.size;
  if (!World::holds(World::placeOf(job.corner.x, job.corner.y)) || wide < 1 || wide > longestSide ||
      tall < 1 || tall > longestSide)
    return false;
  if (!job.isGoal()) return job.clears(job.at);
  if (job.isField() && (tall != 1 || job.material != Tile::grain)) return false;
  if (job.isSite() && tall != 1) return false;
  // Nothing else goes in the column with a hatch
  const bool hatched = std::ranges::contains(job.openings, Tile::hatch, &Opening::what);
  return fits(job.kind, {hatched ? wide - 1 : wide, tall}) && possibleOpenings(job);
}

bool possible(const Inventory& inventory) {
  const auto tool = inventory.tool();
  const bool armed = tool != Tool::hands;
  return inventory.stacks().size() + (armed ? 1 : 0) <= inventory.size() &&
         inventory.uses() <= kind(tool).uses && (inventory.uses() > 0) == armed &&
         std::ranges::all_of(inventory.stacks(), [](const Stack& stack) {
           return stack.count >= 1 && stack.count <= mostInSlot;
         });
}

/** Whether what they're doing now is for their first job, though it may be to make a way to it */
bool busyWithJob(const Person& person) {
  using Doing = Person::Doing;
  if (person.doing == Doing::nothing || person.doing == Doing::moving || person.doing == Doing::crafting ||
      person.doing == Doing::dead)
    return true;
  if (person.jobs.empty()) return false;
  const auto& job = person.jobs.front();
  const auto need = needFor(job.kind);
  if (person.doing == Doing::sleeping || person.doing == Doing::eating)
    return need && doingFor(*need) == person.doing;
  if (job.kind == Job::Kind::make || job.isGoal()) return false; // they take neither
  const bool places = job.places();
  if (person.doing == Doing::digging) return !places;
  if (places || job.kind == Job::Kind::craft) return job.at == person.to;
  const bool builds = person.making && !person.path.empty();
  const bool floors =
      job.kind == Job::Kind::clear && person.path.empty() && person.to == Point{job.at.x, job.at.y + 1};
  return builds || floors;
}

bool possible(const Levels& levels, std::uint64_t now) {
  for (std::size_t i = 0; i < needs.size(); ++i) {
    if (levels.each.at(i).was > needs.at(i).top() || levels.each.at(i).tick > now) return false;
  }
  return true;
}

bool possible(const Person& person, std::uint64_t now) {
  using Doing = Person::Doing;
  if (!World::holds(World::placeOf(person.at.x, person.at.y))) return false;
  if (!person.alive()) {
    if (person.to != person.at || person.start > now || person.end != person.start || !person.jobs.empty() ||
        !person.path.empty())
      return false;
  } else if (person.doing != Doing::nothing) {
    const auto across = std::abs(std::int64_t{person.to.x} - person.at.x);
    const auto down = std::abs(std::int64_t{person.to.y} - person.at.y);
    if (across > 1 || down > 1 || person.start > now || person.end <= now) return false;
  }
  if (!std::ranges::all_of(person.jobs, [](const Job& job) { return possible(job); })) return false;
  if (!inOrder(person.jobs)) return false;
  // Each step has to go from where the one before it ends, last first
  for (std::size_t i = 0; i < person.path.size(); ++i) {
    const auto from = i + 1 < person.path.size()      ? person.path[i + 1].at
                      : person.doing == Doing::moving ? person.to
                                                      : person.at;
    if (!follows(from, person.path[i])) return false;
  }
  return possible(person.levels, now) && person.sight >= 1 && person.sight <= furthestSight &&
         person.judgment <= 1000 && possible(person.carried) && busyWithJob(person);
}

bool possible(const Chunk& chunk) {
  if (chunk.changes == 0) return false;
  for (std::size_t at = 0; at < chunkTiles; ++at) {
    if (chunk.water.get(at) > fullOfWater) return false;
    if (isThing(chunk.front.get(at)) || isThing(chunk.back.get(at))) return false;
  }
  return true;
}

/** Whether each thing is where it says, over empty tiles and no other thing, and each pile lies on something,
 * with no other of the same */
bool possible(World& world, Place place) {
  const auto& piles = world.chunk(place).piles;
  for (const auto& pile : piles) {
    const auto [what, x, y, count] = pile;
    const auto same = [&](const Pile& each) { return each.what == what && each.x == x && each.y == y; };
    if (count == 0 || what == Tile::air || isYoung(what)) return false;
    if (World::placeOf(x, y) != place || std::ranges::count_if(piles, same) != 1) return false;
    if (bears(world.front(x, y)) || !bears(world.front(x, y + 1))) return false;
  }
  for (const auto& thing : world.chunk(place).things) {
    if (!isThing(thing.what) || World::placeOf(thing.x, thing.y) != place) return false;
  }
  for (const auto& thing : world.chunk(place).things) {
    const auto [what, left, bottom, by] = thing;
    for (auto y = bottom; y > bottom - kind(what).tall; --y) {
      for (auto x = left; x < left + kind(what).wide; ++x) {
        const auto* there = world.thingAt(x, y);
        if (world.front(x, y) != Tile::air || there == nullptr || there->x != left || there->y != bottom)
          return false;
      }
    }
  }
  return true;
}

}

void World::save(Writer& writer) const {
  for (const auto place : changed()) saveChunk(writer, place);
}

void World::saveChunk(Writer& writer, Place place) const {
  Put put(writer);
  put(place.x, place.y, chunks.at(place));
}

void World::load(Reader& reader) {
  last = nullptr;
  chunks.clear();
  byKind = {};
  const auto count = reader.take<std::uint32_t>();
  Place before{0, 0};
  for (std::uint32_t i = 0; i < count && reader.good(); ++i) {
    const auto x = reader.take<std::int32_t>();
    const auto y = reader.take<std::int32_t>();
    const Place place{x, y};
    const bool inOrder = i == 0 || std::tuple(before.y, before.x) < std::tuple(y, x);
    if (!inOrder || !holds(place)) reader.refuse();
    before = place;
    Chunk chunk;
    Take take(reader);
    take(chunk);
    if (!possible(chunk)) reader.refuse();
    if (!reader.good()) continue;
    for (const auto& thing : chunk.things) list(thing);
    chunks.emplace(place, std::move(chunk));
  }
}

bool Sim::possible(const Plant& plant) {
  const auto [x, y] = plant.at;
  return plant.tick > ticks && World::holds(World::placeOf(x, y)) && isYoung(world.front(x, y)) &&
         person(plant.planter) != nullptr;
}

bool Sim::possibleFruit(const Plant& plant) const {
  return plant.tick > ticks && World::holds(World::placeOf(plant.at.x, plant.at.y)) &&
         person(plant.planter) != nullptr;
}

std::vector<std::uint8_t> Sim::saveStart() const {
  Writer writer;
  Put put(writer);
  put(mark, saveVersion, generatorVersion, world.from());
  fields(put);
  put(static_cast<std::uint32_t>(world.changed().size()));
  return std::move(writer.bytes);
}

std::vector<std::uint8_t> Sim::saveChunk(Place place) const {
  Writer writer;
  world.saveChunk(writer, place);
  return std::move(writer.bytes);
}

std::vector<std::uint8_t> Sim::save() const {
  Writer writer;
  writer.bytes = saveStart();
  world.save(writer);
  writer.add(checksum(writer.bytes));
  return std::move(writer.bytes);
}

std::optional<Sim> Sim::load(std::span<const std::uint8_t> bytes) {
  constexpr auto ending = sizeof(std::uint64_t);
  if (bytes.size() < ending) return std::nullopt;
  const auto body = bytes.first(bytes.size() - ending);
  if (Reader(bytes.last(ending)).take<std::uint64_t>() != checksum(body)) return std::nullopt;
  return loadParts(body);
}

std::optional<Sim> Sim::loadParts(std::span<const std::uint8_t> bytes) {
  Reader reader(bytes);
  if (reader.take<std::uint32_t>() != mark || reader.take<std::uint32_t>() != saveVersion ||
      reader.take<std::uint32_t>() != generatorVersion)
    return std::nullopt;
  Sim sim(reader.take<std::uint64_t>());
  Take take(reader);
  sim.fields(take);
  sim.world.load(reader);
  if (!reader.good() || !reader.finished()) return std::nullopt;
  if (!std::ranges::all_of(sim.orders,
                           [&sim](const auto& each) { return sim.refusal(each.second) == Refusal::none; }))
    return std::nullopt;
  if (!std::ranges::all_of(sim.plants, [&sim](const auto& each) { return sim.possible(each.second); }))
    return std::nullopt;
  if (!std::ranges::all_of(sim.bearing, [&sim](const auto& each) { return sim.possibleFruit(each.second); }))
    return std::nullopt;
  if (!std::ranges::all_of(sim.shared, [](const Shared& each) {
        return each.goal.isGoal() && core::possible(each.goal) && (each.done() || !each.broken);
      }))
    return std::nullopt;
  if (!std::ranges::all_of(sim.world.changed(),
                           [&sim](Place place) { return core::possible(sim.world, place); }))
    return std::nullopt;
  sim.listAll();
  sim.presence = {};
  std::uint32_t number = 0;
  sim.living = 0;
  for (auto& person : sim.people) {
    if (!core::possible(person, sim.ticks)) return std::nullopt;
    if (person.doing == Person::Doing::nothing) person.to = person.at;
    ++number;
    if (person.alive()) {
      sim.presence.enter(number, person.at);
      ++sim.living;
    }
    for (const auto& job : person.jobs) {
      sim.claim(job, number);
      if (job.isUnderway()) {
        sim.builders.insert(number);
        sim.hands[{job.corner.x, job.corner.y, job.kind}].push_back(number);
      }
      sim.note(job, number);
    }
  }
  return sim;
}

}
