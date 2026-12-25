#include "world.hpp"

#include "fields.hpp"
#include "generate.hpp"
#include "random.hpp"

#include <algorithm>
#include <tuple>
#include <utility>
#include <vector>

namespace core {

namespace {

static_assert(chunkSize == 1 << 5);

Chunk make(std::uint64_t seed, Place place) {
  if (!World::holds(place)) {
    std::array<Tile, chunkTiles> bedrock{};
    bedrock.fill(Tile::bedrock);
    return {.front = Layer<Tile>(bedrock), .back = Layer<Tile>(bedrock), .water = {}, .changedBy = {}};
  }
  const auto land = generate(seed, place.x * chunkSize, place.y * chunkSize, chunkSize, chunkSize);
  return {.front = Layer<Tile>(std::span(land.front).first<chunkTiles>()),
          .back = Layer<Tile>(std::span(land.back).first<chunkTiles>()),
          .water = {},
          .changedBy = {}};
}

}

std::size_t World::Spread::operator()(Place place) const {
  const auto both =
      std::uint64_t{static_cast<std::uint32_t>(place.y)} << 32 | static_cast<std::uint32_t>(place.x);
  return static_cast<std::size_t>(mix(both));
}

Chunk& World::lookUp(Place place) {
  const auto found = chunks.find(place);
  auto& chunk =
      found != chunks.end() ? found->second : chunks.emplace(place, make(seed, place)).first->second;
  chunk.used = true;
  return chunk;
}

void World::set(std::int32_t x, std::int32_t y, Tile tile, std::uint32_t who) {
  auto& chunk = find(placeOf(x, y));
  if (chunk.front.get(at(x, y)) == tile) return;
  chunk.front.set(at(x, y), tile);
  chunk.changedBy.set(at(x, y), who);
  ++chunk.changes;
}

void World::look(Place place, std::span<Tile, 2 * chunkTiles> seen) const {
  const auto copy = [seen](const Chunk& chunk) {
    for (std::size_t tile = 0; tile < chunkTiles; ++tile) {
      seen[tile] = chunk.front.get(tile);
      seen[chunkTiles + tile] = chunk.back.get(tile);
    }
  };
  const auto found = chunks.find(place);
  if (found != chunks.end()) {
    copy(found->second);
  } else {
    copy(make(seed, place));
  }
}

std::uint32_t World::changes(Place place) const {
  const auto found = chunks.find(place);
  return found != chunks.end() ? found->second.changes : 0;
}

void World::forget() {
  last = nullptr; // so that the next to ask for it is noticed
  std::erase_if(chunks, [](auto& entry) {
    auto& chunk = entry.second;
    return !std::exchange(chunk.used, false) && chunk.changes == 0;
  });
}

std::vector<Place> World::changed() const {
  std::vector<Place> places;
  for (const auto& [place, chunk] : chunks) {
    if (chunk.changes > 0) places.push_back(place);
  }
  std::ranges::sort(places, {}, [](Place place) { return std::tuple(place.y, place.x); });
  return places;
}

std::uint64_t World::hash() const {
  Hash hash;
  Put put(hash);
  put(seed);
  for (const auto place : changed()) put(place.x, place.y, chunks.at(place));
  return hash.value();
}

std::uint64_t World::landHash(Place first, std::int32_t wide, std::int32_t tall) {
  Hash hash;
  Put put(hash);
  for (std::int32_t y = 0; y < tall; ++y) {
    for (std::int32_t x = 0; x < wide; ++x) find({first.x + x, first.y + y}).layers(put);
  }
  return hash.value();
}

}
