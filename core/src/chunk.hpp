#pragma once

#include "bytes.hpp"
#include "hash.hpp"
#include "tiles.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace core {

/** Which tile, with y going down */
struct Point {
  std::int32_t x = 0;
  std::int32_t y = 0;
  bool operator==(const Point&) const = default;
  void fields(this auto& self, auto& visit) { visit(self.x, self.y); }
};

inline constexpr std::int32_t chunkSize = 32;
inline constexpr std::size_t chunkTiles = std::size_t{chunkSize} * chunkSize;

/** One thing about every tile in a chunk, row by row. While they're all the same it takes no more room than
 * one. */
template <typename Value> class Layer {
public:
  Layer() = default;
  explicit Layer(std::span<const Value, chunkTiles> values) : same(values.front()) {
    if (std::ranges::all_of(values, [this](Value value) { return value == same; })) return;
    each = std::make_unique<std::array<Value, chunkTiles>>();
    std::ranges::copy(values, each->begin());
  }

  [[nodiscard]] Value get(std::size_t at) const { return each ? (*each)[at] : same; }

  void set(std::size_t at, Value value) {
    if (get(at) == value) return;
    if (!each) {
      each = std::make_unique<std::array<Value, chunkTiles>>();
      each->fill(same);
    }
    (*each)[at] = value;
  }

  /** The same whether or not it has been spread out */
  void addTo(Hash& hash) const {
    for (std::size_t at = 0; at < chunkTiles; ++at) hash.add(get(at));
  }

  /** As runs of the same value: how many, and what */
  void addTo(Writer& writer) const {
    for (std::size_t at = 0; at < chunkTiles;) {
      const auto start = at;
      const auto value = get(start);
      while (at < chunkTiles && get(at) == value) ++at;
      writer.add(static_cast<std::uint16_t>(at - start));
      writer.add(value);
    }
  }
  /** Reads those back, where no value can be more than `last` */
  static Layer takeFrom(Reader& reader, Value last) {
    std::array<Value, chunkTiles> values{};
    for (std::size_t at = 0; at < chunkTiles;) {
      const std::size_t count = reader.take<std::uint16_t>();
      const auto value = reader.take(last);
      if (count == 0 || count > chunkTiles - at) reader.refuse();
      if (!reader.good()) return {};
      for (const auto end = at + count; at < end; ++at) values.at(at) = value;
    }
    return Layer(values);
  }

private:
  Value same{};
  std::unique_ptr<std::array<Value, chunkTiles>> each;
};

inline constexpr std::uint8_t fullOfWater = 240;

/** Something put in the world that isn't a tile, such as a door. The tiles it takes up stay empty, so anyone
 * can walk through it. */
struct Thing {
  /** One that isThing() */
  Tile what;
  /** The bottom left of the tiles it takes up */
  std::int32_t x;
  std::int32_t y;
  /** The number of whoever put it there */
  std::uint32_t by;

  void fields(this auto& self, auto& visit) { visit(self.what, self.x, self.y, self.by); }
  [[nodiscard]] bool covers(std::int32_t column, std::int32_t row) const {
    return column >= x && column < x + kind(what).wide && row <= y && row > y - kind(what).tall;
  }
};

/** Things that lie loose on the ground, such as fruit that fell. What's in the tile stays, so anyone can walk
 * through it, and there's one for each kind of thing in a tile. */
struct Pile {
  Tile what;
  std::int32_t x;
  std::int32_t y;
  std::uint32_t count;

  void fields(this auto& self, auto& visit) { visit(self.what, self.x, self.y, self.count); }
};

struct Chunk {
  Layer<Tile> front;
  /** The wall behind, or air for open sky */
  Layer<Tile> back;
  /** From 0 for dry to fullOfWater. Nothing moves it yet. */
  Layer<std::uint8_t> water;
  /** The number of whoever last dug or built each tile, or 0 for one as it was generated */
  Layer<std::uint32_t> changedBy;
  /** Those with their bottom left here, in the order they came */
  std::vector<Thing> things{};
  /** In the order they came to be */
  std::vector<Pile> piles{};
  /** How many times a tile, a thing or a pile has been changed. At 0 the chunk can be thrown away, and made
   * again. */
  std::uint32_t changes = 0;
  /** Whether it has been asked for since World::forget() last went through them. Not saved or hashed, as it
   * makes no difference to the land. */
  bool used = false;

  void fields(this auto& self, auto& visit) {
    visit(self.changes, self.things, self.piles);
    self.layers(visit);
  }
  /** What its land is, however it came to be */
  void layers(this auto& self, auto& visit) { visit(self.front, self.back, self.water, self.changedBy); }
};

}
