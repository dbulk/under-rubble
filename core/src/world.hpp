#pragma once

#include "bytes.hpp"
#include "chunk.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

namespace core {

/** Where a chunk is, counted in chunks */
struct Place {
  std::int32_t x;
  std::int32_t y;
  constexpr Place(std::int32_t across, std::int32_t down) : x(across), y(down) {}
  bool operator==(const Place&) const = default;
};

/** The land, in chunks that are made from the seed when first asked for. It goes on as far as anyone does. */
class World {
public:
  /** The furthest tile from the middle, any way. Past it is bedrock, so that sums can't overflow. */
  static constexpr std::int32_t reach = 1 << 30;

  /** For a map by place. std::hash is different on each machine. Even so, nothing may depend on the order
   * things are in one. */
  struct Spread {
    std::size_t operator()(Place place) const;
  };

  explicit World(std::uint64_t from) : seed(from) {}

  /** The seed it's made from */
  [[nodiscard]] std::uint64_t from() const { return seed; }

  [[nodiscard]] Tile front(std::int32_t x, std::int32_t y) {
    return chunk(placeOf(x, y)).front.get(at(x, y));
  }
  [[nodiscard]] Tile back(std::int32_t x, std::int32_t y) { return chunk(placeOf(x, y)).back.get(at(x, y)); }
  [[nodiscard]] std::uint32_t changedBy(std::int32_t x, std::int32_t y) {
    return chunk(placeOf(x, y)).changedBy.get(at(x, y));
  }

  /** Digs or builds a tile. Who did it is their number, from 1. */
  void set(std::int32_t x, std::int32_t y, Tile tile, std::uint32_t who);

  /** Builds the wall behind a tile */
  void setBack(std::int32_t x, std::int32_t y, Tile tile, std::uint32_t who);

  /** The thing that takes up a tile, or null. It's only good until something changes. */
  [[nodiscard]] const Thing* thingAt(std::int32_t x, std::int32_t y);
  /** Puts one where there's room for it */
  void put(const Thing& thing);
  /** Takes away the one that takes up a tile */
  void take(std::int32_t x, std::int32_t y);
  /** Every one of a kind there is in the world, from the top down and then from the left, however far away */
  [[nodiscard]] std::span<const Thing> all(Tile what) const {
    return byKind.at(static_cast<std::size_t>(what));
  }
  /** Those with their bottom left in a chunk, without making it */
  [[nodiscard]] std::span<const Thing> things(Place place) const;

  // Loose things always lie in a tile that doesn't bear them, on one that does. set() sees to that: they fall
  // when what's under them goes, and are pushed up by what's put where they are.

  /** How many of something lie in a tile */
  [[nodiscard]] std::uint32_t lying(std::int32_t x, std::int32_t y, Tile what);
  /** The row that something let go of in a tile comes to lie in */
  [[nodiscard]] std::int32_t rowUnder(std::int32_t x, std::int32_t y);
  /** Lets go of some in a tile, or over it if they'd lie on it, and says which row they come to lie in */
  std::int32_t let(std::int32_t x, std::int32_t y, Tile what, std::uint32_t count);
  /** Takes some of those in a tile, or as many as there are, and says how many that is */
  std::uint32_t pickUp(std::int32_t x, std::int32_t y, Tile what, std::uint32_t most);
  /** Copies a chunk's piles. One that isn't in memory is made and not kept, as for look(). */
  [[nodiscard]] std::vector<Pile> piles(Place place) const;

  /** The chunk at a place, made now if it isn't there. It's only good until the next forget(). */
  const Chunk& chunk(Place place) { return find(place); }

  /** Copies a chunk's fronts, then its walls behind. One that isn't in memory is made and not kept, so that
   * looking around takes no room. */
  void look(Place place, std::span<Tile, 2 * chunkTiles> seen) const;

  /** How many times a chunk or what's in it has been changed, without making it */
  [[nodiscard]] std::uint32_t changes(Place place) const;

  /** Where the chunks that changed are, always in the same order */
  [[nodiscard]] std::vector<Place> changed() const;

  /** Throws away the chunks that nobody has changed, and that haven't been asked for since the last time. So
   * those in use stay, and don't all have to be made again at once. */
  void forget();

  /** How many chunks are in memory */
  [[nodiscard]] std::size_t held() const { return chunks.size(); }

  /** Everything about the land that what happens next depends on. Looking around doesn't change it. */
  [[nodiscard]] std::uint64_t hash() const;

  /** What the land is in a rectangle of chunks, whether or not anyone has changed it */
  [[nodiscard]] std::uint64_t landHash(Place first, std::int32_t wide, std::int32_t tall);

  /** Writes the chunks that changed, but not how many. The rest can be made again. */
  void save(Writer& writer) const;
  /** Writes one of them, just as save() does */
  void saveChunk(Writer& writer, Place place) const;
  /** Takes back how many and then each, in place of any there are now. After a refusal it's not to be used.
   */
  void load(Reader& reader);

  /** Whether a chunk is within reach */
  static constexpr bool holds(Place place) {
    constexpr auto edge = reach / chunkSize;
    return place.x >= -edge && place.x < edge && place.y >= -edge && place.y < edge;
  }
  static constexpr Place placeOf(std::int32_t x, std::int32_t y) { return {x >> 5, y >> 5}; }

  /** Where a tile, a wall behind or a thing has changed since the last time this was asked, some of it maybe
   * more than once. A thing is only at its bottom left. */
  [[nodiscard]] std::vector<Point> takeTouched() { return std::exchange(touched, {}); }

private:
  std::uint64_t seed;
  std::unordered_map<Place, Chunk, Spread> chunks;
  /** What's in the chunks' own lists, by what it is, so that nobody has to go through them all to find one.
   * It can be worked out again, so it isn't hashed or saved. */
  std::array<std::vector<Thing>, kinds.size()> byKind;

  /** It's emptied at the end of every tick, so it isn't hashed or saved */
  std::vector<Point> touched;

  /** The last chunk found, as what's asked for next is nearly always in it too. Null once it may be gone. */
  Chunk* last = nullptr;
  Place lastPlace{0, 0};

  Chunk& find(Place place) {
    if (last == nullptr || place != lastPlace) {
      last = &lookUp(place);
      lastPlace = place;
    }
    return *last;
  }
  Chunk& lookUp(Place place);
  /** Lets go of everything lying in a tile */
  void dislodge(std::int32_t x, std::int32_t y);
  void list(const Thing& thing);
  static constexpr std::size_t at(std::int32_t x, std::int32_t y) {
    return static_cast<std::size_t>(y & (chunkSize - 1)) * chunkSize +
           static_cast<std::size_t>(x & (chunkSize - 1));
  }
};

}
