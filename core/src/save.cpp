// What a save is made of, all in one place. Raise saveVersion whenever any of it changes.
//
// It starts with a mark, the two versions, the seed and the tick, then has the people, what's in the
// chest, the orders waiting, how many chunks changed and each of those, and ends with a checksum of
// everything before it. One in parts is the same, cut before each chunk, without the checksum.
#include "bytes.hpp"
#include "generate.hpp"
#include "hash.hpp"
#include "sim.hpp"

#include <array>
#include <cstdlib>
#include <tuple>
#include <utility>

namespace core {

namespace {

constexpr std::uint32_t mark = 0x4C425552; // "RUBL"
constexpr std::uint8_t fullOfWater = 240;

std::uint64_t checksum(std::span<const std::uint8_t> bytes) {
  Hash hash;
  for (const auto byte : bytes) hash.add(byte);
  return hash.value();
}

void add(Writer& writer, Point point) {
  writer.add(point.x);
  writer.add(point.y);
}

Point takePoint(Reader& reader) {
  const auto x = reader.take<std::int32_t>();
  const auto y = reader.take<std::int32_t>();
  return {x, y};
}

void add(Writer& writer, Size size) {
  writer.add(size.wide);
  writer.add(size.tall);
}

Size takeSize(Reader& reader) {
  const auto wide = reader.take<std::int32_t>();
  const auto tall = reader.take<std::int32_t>();
  return {wide, tall};
}

/** As runs of the same value: how many, and what */
template <typename Value> void add(Writer& writer, const Layer<Value>& layer) {
  for (std::size_t at = 0; at < chunkTiles;) {
    const auto start = at;
    const auto value = layer.get(start);
    while (at < chunkTiles && layer.get(at) == value) ++at;
    writer.add(static_cast<std::uint16_t>(at - start));
    writer.add(value);
  }
}

template <typename Value> Layer<Value> takeLayer(Reader& reader, Value last) {
  std::array<Value, chunkTiles> values{};
  for (std::size_t at = 0; at < chunkTiles;) {
    const std::size_t count = reader.take<std::uint16_t>();
    const auto value = reader.take(last);
    if (count == 0 || count > chunkTiles - at) reader.refuse();
    if (!reader.good()) return {};
    for (const auto end = at + count; at < end; ++at) values.at(at) = value;
  }
  return Layer<Value>(values);
}

void add(Writer& writer, const Inventory& inventory) {
  writer.add(inventory.size());
  writer.add(static_cast<std::uint32_t>(inventory.stacks().size()));
  for (const auto& stack : inventory.stacks()) {
    writer.add(stack.what);
    writer.add(stack.count);
  }
}

Inventory takeInventory(Reader& reader) {
  const auto slots = reader.take<std::uint32_t>();
  const auto used = reader.take(slots);
  std::vector<Stack> stacks;
  for (std::uint32_t i = 0; i < used && reader.good(); ++i) {
    const auto what = reader.take(static_cast<Tile>(kinds.size() - 1));
    const auto count = reader.take(mostInSlot);
    if (count == 0) reader.refuse();
    stacks.push_back({what, count});
  }
  return {slots, std::move(stacks)};
}

void add(Writer& writer, const Person& person) {
  add(writer, person.at);
  writer.add(person.doing);
  if (person.doing != Person::Doing::nothing) {
    add(writer, person.to);
    writer.add(person.start);
    writer.add(person.end);
  }
  writer.add(static_cast<std::uint32_t>(person.jobs.size()));
  for (const auto& job : person.jobs) {
    writer.add(job.kind);
    add(writer, job.at);
    writer.add(job.material);
    writer.add(job.part);
    if (job.kind != Job::Kind::clear) continue;
    add(writer, job.corner);
    add(writer, job.size);
    writer.add(static_cast<std::uint8_t>(job.fromRight));
    writer.add(static_cast<std::uint8_t>(job.again));
  }
  writer.add(static_cast<std::uint32_t>(person.path.size()));
  for (const auto& step : person.path) {
    add(writer, step.at);
    writer.add(step.how);
  }
  writer.add(static_cast<std::uint8_t>(person.making));
  writer.add(person.closest);
  writer.add(person.tries);
  writer.add(person.waited);
  writer.add(person.sight);
  add(writer, person.carried);
}

/** Refuses anyone who couldn't be as they are, as the rules count on it */
Person takePerson(Reader& reader, std::uint64_t now) {
  using Doing = Person::Doing;
  Person person;
  person.at = person.to = takePoint(reader);
  if (!World::holds(World::placeOf(person.at.x, person.at.y))) reader.refuse();
  person.doing = reader.take(Doing::placing);
  if (person.doing != Doing::nothing) {
    person.to = takePoint(reader);
    person.start = reader.take<std::uint64_t>();
    person.end = reader.take<std::uint64_t>();
    const auto across = std::abs(std::int64_t{person.to.x} - person.at.x);
    const auto down = std::abs(std::int64_t{person.to.y} - person.at.y);
    if (across > 1 || down > 1 || person.start > now || person.end <= now) reader.refuse();
  }
  const auto jobs = reader.take<std::uint32_t>();
  for (std::uint32_t i = 0; i < jobs && reader.good(); ++i) {
    const auto kind = reader.take(Job::Kind::clear);
    const auto at = takePoint(reader);
    const auto material = reader.take(static_cast<Tile>(kinds.size() - 1));
    const auto part = reader.take(Job::Part::back);
    if ((kind == Job::Kind::place) != (material != Tile::air)) reader.refuse();
    if (part == Job::Part::back && kind != Job::Kind::walk) reader.refuse();
    Job job{.kind = kind, .at = at, .material = material, .part = part};
    if (kind == Job::Kind::clear) {
      job.corner = takePoint(reader);
      job.size = takeSize(reader);
      job.fromRight = reader.take(std::uint8_t{1}) != 0;
      job.again = reader.take(std::uint8_t{1}) != 0;
      // The order of these matters, as sums with a corner out of reach could overflow
      const auto [wide, tall] = job.size;
      if (!World::holds(World::placeOf(job.corner.x, job.corner.y)) || wide < 1 || wide > longestSide ||
          tall < 1 || tall > longestSide || !job.clears(at))
        reader.refuse();
    }
    person.jobs.push_back(job);
  }
  if (!inOrder(person.jobs)) reader.refuse();
  const auto steps = reader.take<std::uint32_t>();
  for (std::uint32_t i = 0; i < steps && reader.good(); ++i) {
    const auto at = takePoint(reader);
    person.path.push_back({at, reader.take(How::ladder)});
  }
  // Each step has to go from where the one before it ends, last first
  for (std::size_t i = 0; i < person.path.size() && reader.good(); ++i) {
    const auto from = i + 1 < person.path.size()      ? person.path[i + 1].at
                      : person.doing == Doing::moving ? person.to
                                                      : person.at;
    if (!follows(from, person.path[i])) reader.refuse();
  }
  person.making = reader.take(std::uint8_t{1}) != 0;
  person.closest = reader.take<std::uint32_t>();
  person.tries = reader.take<std::uint32_t>();
  person.waited = reader.take<std::uint32_t>();
  person.sight = reader.take<std::int32_t>();
  if (person.sight < 1 || person.sight > furthestSight) reader.refuse();
  person.carried = takeInventory(reader);
  // Digging and placing are always for the first job, though it may be to make a way to it
  const bool places = !person.jobs.empty() && person.jobs.front().kind == Job::Kind::place;
  if (person.doing == Doing::digging && (person.jobs.empty() || places)) reader.refuse();
  if (person.doing == Doing::placing) {
    const bool builds = !person.jobs.empty() && !places && person.making && !person.path.empty();
    const auto at = person.jobs.empty() ? person.at : person.jobs.front().at;
    const bool floors = !person.jobs.empty() && person.jobs.front().kind == Job::Kind::clear &&
                        person.path.empty() && person.to == Point{at.x, at.y + 1};
    if (!builds && !floors && !(places && at == person.to)) reader.refuse();
  }
  return person;
}

}

void World::save(Writer& writer) const {
  for (const auto place : changed()) saveChunk(writer, place);
}

void World::saveChunk(Writer& writer, Place place) const {
  const auto& chunk = chunks.at(place);
  writer.add(place.x);
  writer.add(place.y);
  writer.add(chunk.changes);
  add(writer, chunk.front);
  add(writer, chunk.back);
  add(writer, chunk.water);
  add(writer, chunk.changedBy);
}

void World::load(Reader& reader) {
  last = nullptr;
  chunks.clear();
  const auto count = reader.take<std::uint32_t>();
  Place before{0, 0};
  for (std::uint32_t i = 0; i < count && reader.good(); ++i) {
    const auto x = reader.take<std::int32_t>();
    const auto y = reader.take<std::int32_t>();
    const Place place{x, y};
    const bool inOrder = i == 0 || std::tuple(before.y, before.x) < std::tuple(y, x);
    if (!inOrder || !holds(place)) reader.refuse();
    before = place;
    constexpr auto lastTile = static_cast<Tile>(kinds.size() - 1);
    Chunk chunk;
    chunk.changes = reader.take<std::uint32_t>();
    if (chunk.changes == 0) reader.refuse();
    chunk.front = takeLayer(reader, lastTile);
    chunk.back = takeLayer(reader, lastTile);
    chunk.water = takeLayer(reader, fullOfWater);
    chunk.changedBy = takeLayer(reader, UINT32_MAX);
    if (reader.good()) chunks.emplace(place, std::move(chunk));
  }
}

std::vector<std::uint8_t> Sim::saveStart() const {
  Writer writer;
  writer.add(mark);
  writer.add(saveVersion);
  writer.add(generatorVersion);
  writer.add(world.from());
  writer.add(ticks);
  writer.add(static_cast<std::uint32_t>(people.size()));
  for (const auto& person : people) add(writer, person);
  for (std::size_t what = 0; what < kinds.size(); ++what) writer.add(hoard.count(static_cast<Tile>(what)));
  writer.add(static_cast<std::uint32_t>(orders.size()));
  for (const auto& [tick, order] : orders) {
    writer.add(tick);
    writer.add(order.person);
    writer.add(order.kind);
    add(writer, order.at);
    writer.add(order.material);
    add(writer, order.size);
  }
  writer.add(static_cast<std::uint32_t>(world.changed().size()));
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
  sim.ticks = reader.take<std::uint64_t>();
  sim.people.clear();
  sim.presence = {};
  const auto count = reader.take<std::uint32_t>();
  for (std::uint32_t i = 0; i < count && reader.good(); ++i) {
    sim.people.push_back(takePerson(reader, sim.ticks));
    sim.presence.enter(i + 1, sim.people.back().at);
  }
  for (std::size_t what = 0; what < kinds.size(); ++what) {
    sim.hoard.add(static_cast<Tile>(what), reader.take<std::uint64_t>());
  }
  const auto waiting = reader.take<std::uint32_t>();
  for (std::uint32_t i = 0; i < waiting && reader.good(); ++i) {
    Order order{};
    order.tick = reader.take<std::uint64_t>();
    order.person = reader.take<std::uint32_t>();
    order.kind = reader.take(orderKinds.back().kind);
    order.at = takePoint(reader);
    order.material = reader.take(static_cast<Tile>(kinds.size() - 1));
    order.size = takeSize(reader);
    if (!sim.order(order)) reader.refuse(); // its tick has been
  }
  sim.world.load(reader);
  if (!reader.good() || !reader.finished()) return std::nullopt;
  return sim;
}

}
