#pragma once

#include "hash.hpp"
#include "tiles.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace core {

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

private:
  Value same{};
  std::unique_ptr<std::array<Value, chunkTiles>> each;
};

struct Chunk {
  Layer<Tile> front;
  /** The wall behind, or air for open sky */
  Layer<Tile> back;
  /** From 0 for dry to 240 for full. Nothing moves it yet. */
  Layer<std::uint8_t> water;
  /** The number of whoever last dug or built each tile, or 0 for one as it was generated */
  Layer<std::uint32_t> changedBy;
  /** How many times a tile has been changed. At 0 the chunk can be thrown away, and made again. */
  std::uint32_t changes = 0;
};

}
