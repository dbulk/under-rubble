#include "generate.hpp"

#include "crops.hpp"
#include "random.hpp"
#include "trees.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>

namespace core {

namespace {

constexpr std::int32_t crust = 4; // rows of earth left over the highest caves
constexpr int smoothing = 5;
constexpr std::int32_t one = 1 << 16; // fractions are out of this

// How much is open before smoothing. It varies from place to place, so there is solid rock as well as caves.
constexpr std::int32_t leastOpen = one * 36 / 100;
constexpr std::int32_t mostOpen = one * 48 / 100;

constexpr std::int32_t stoneDepth = 48; // under the surface, on average, and up to this much more or less
constexpr std::int32_t graniteDepth = 2800;
constexpr std::int32_t graniteWobble = 200;

/** Hills of several sizes, added together. The distance is a power of two. */
struct Wave {
  std::int32_t height;
  int distance;
};
constexpr std::array<Wave, 4> waves{{{36, 9}, {10, 6}, {4, 5}, {2, 3}}};

/** An ore, in veins that start between two depths */
struct Ore {
  Tile tile;
  Purpose purpose;
  std::int32_t from, to;
  std::uint32_t veins; // that start in each square of `patch` tiles
  std::uint32_t size;
};
constexpr std::int32_t patch = 32;
constexpr std::array<Ore, 3> ores{{{Tile::coal, Purpose::coal, 6, 3400, 3, 9},
                                   {Tile::copper, Purpose::copper, 24, 2600, 2, 7},
                                   {Tile::iron, Purpose::iron, 300, bottom, 2, 6}}};
constexpr std::int32_t longest = 9; // steps in the longest vein, so how far away one can start

constexpr std::int32_t grove = 8;  // columns to each tree
constexpr std::int32_t wander = 6; // how many of them it may stand in, which keeps trees 3 apart

/** Smoothly changing numbers from 0 to `one`, with a new one picked every 2^size tiles */
std::int32_t noise(std::uint64_t seed, Purpose purpose, std::int32_t x, std::int32_t y, int size,
                   std::uint32_t turn = 0) {
  const auto ease = [size](std::int32_t at) {
    const std::int64_t part = std::int64_t{at & ((1 << size) - 1)} << (16 - size);
    return (part * part * (3 * std::int64_t{one} - 2 * part)) >> 32;
  };
  const auto corner = [&](std::int32_t right, std::int32_t down) {
    return static_cast<std::int64_t>(roll(seed, purpose, (x >> size) + right, (y >> size) + down, turn) >>
                                     48);
  };
  const auto between = [](std::int64_t a, std::int64_t b, std::int64_t part) {
    return a + (((b - a) * part) >> 16);
  };
  const auto across = ease(x);
  const auto high = between(corner(0, 0), corner(1, 0), across);
  const auto low = between(corner(0, 1), corner(1, 1), across);
  return static_cast<std::int32_t>(between(high, low, ease(y)));
}

/** Makes one rectangle. What it reads around the edges is worked out again, and never asked of a neighbor. */
class Generator {
public:
  Generator(std::uint64_t from, std::int32_t x, std::int32_t y, std::int32_t width, std::int32_t height)
      : seed(from), left(x), top(y), wide(width), tall(height) {
    for (std::int32_t column = 0; column < outerWide; ++column) {
      ground.push_back(surface(seed, left - smoothing + column));
    }
  }

  Land make() {
    const auto size = static_cast<std::size_t>(wide) * static_cast<std::size_t>(tall);
    land.front.assign(size, Tile::air);
    land.back.assign(size, Tile::air);
    hollow();
    fill();
    for (const auto& ore : ores) mine(ore);
    plant();
    sow();
    return std::move(land);
  }

private:
  std::uint64_t seed;
  std::int32_t left, top, wide, tall;
  // Smoothing reads one tile further out each time
  std::int32_t outerWide = wide + 2 * smoothing;
  std::int32_t outerTall = tall + 2 * smoothing;
  std::vector<std::int32_t> ground; // the surface, for each outer column
  std::vector<std::uint8_t> rock;   // 1 for solid and 0 for open, over the outer rectangle
  Land land;

  [[nodiscard]] std::size_t outer(std::int32_t column, std::int32_t row) const {
    return static_cast<std::size_t>(row) * static_cast<std::size_t>(outerWide) +
           static_cast<std::size_t>(column);
  }
  [[nodiscard]] std::size_t inner(std::int32_t column, std::int32_t row) const {
    return static_cast<std::size_t>(row) * static_cast<std::size_t>(wide) + static_cast<std::size_t>(column);
  }
  [[nodiscard]] std::int32_t groundAt(std::int32_t column) const {
    return ground[static_cast<std::size_t>(column) + smoothing];
  }

  /** Noise, where each tile then becomes what most of those around it are, which turns it into caves */
  void hollow() {
    std::vector<std::uint8_t> fixed;
    for (std::int32_t row = 0; row < outerTall; ++row) {
      const auto y = top - smoothing + row;
      for (std::int32_t column = 0; column < outerWide; ++column) {
        const auto x = left - smoothing + column;
        const auto high = ground[static_cast<std::size_t>(column)];
        const bool settled = y <= high + crust || y >= bottom;
        fixed.push_back(settled ? 1 : 0);
        rock.push_back(settled ? (y >= high ? 1 : 0) : (opens(x, y) ? 0 : 1));
      }
    }
    std::vector<std::uint8_t> before;
    for (int pass = 0; pass < smoothing; ++pass) {
      before = rock;
      for (std::int32_t row = 1; row < outerTall - 1; ++row) {
        for (std::int32_t column = 1; column < outerWide - 1; ++column) {
          const auto at = outer(column, row);
          if (fixed[at] != 0) continue;
          int around = 0;
          for (std::int32_t down = -1; down <= 1; ++down) {
            const auto middle = outer(column, row + down);
            around += before[middle - 1] + before[middle] + before[middle + 1];
          }
          rock[at] = around >= 5 ? 1 : 0;
        }
      }
    }
  }

  [[nodiscard]] bool opens(std::int32_t x, std::int32_t y) const {
    const auto here = noise(seed, Purpose::openness, x, y, 7);
    const auto open =
        leastOpen + static_cast<std::int32_t>((std::int64_t{mostOpen - leastOpen} * here) >> 16);
    return below(roll(seed, Purpose::caves, x, y), one) < open;
  }

  /** Earth, then stone, then granite, both in front and behind */
  void fill() {
    for (std::int32_t row = 0; row < tall; ++row) {
      for (std::int32_t column = 0; column < wide; ++column) {
        if (top + row < groundAt(column)) continue;
        const auto tile = layer(column, row);
        land.back[inner(column, row)] = tile;
        if (rock[outer(column + smoothing, row + smoothing)] != 0) land.front[inner(column, row)] = tile;
      }
    }
  }

  [[nodiscard]] Tile layer(std::int32_t column, std::int32_t row) const {
    const auto y = top + row;
    const auto depth = y - groundAt(column);
    if (y >= bottom) return Tile::bedrock;
    if (depth <= crust) return Tile::earth;
    const auto off = noise(seed, Purpose::layers, left + column, y, 4) - one / 2; // up to half either way
    if (y > graniteDepth + off * graniteWobble / (one / 2)) return Tile::granite;
    return depth > stoneDepth + off * stoneDepth / (one / 2) ? Tile::stone : Tile::earth;
  }

  /** Each vein wanders from where it starts, and doesn't fill caves. Where two cross, the first keeps the
   * tile. */
  void mine(const Ore& ore) {
    const auto first = [](std::int32_t edge) { return (edge - longest) / patch - 1; };
    const auto last = [](std::int32_t edge) { return (edge + longest) / patch + 1; };
    for (auto y = first(top); y <= last(top + tall); ++y) {
      for (auto x = first(left); x <= last(left + wide); ++x) {
        for (std::uint32_t vein = 0; vein < ore.veins; ++vein) dig(ore, x, y, vein * 16);
      }
    }
  }

  void dig(const Ore& ore, std::int32_t patchX, std::int32_t patchY, std::uint32_t turn) {
    const auto start = roll(seed, ore.purpose, patchX, patchY, turn);
    auto x = patchX * patch + below(start, patch);
    auto y = patchY * patch + below(start << 32, patch);
    if (x < left - longest || x >= left + wide + longest) return;
    if (y < top - longest || y >= top + tall + longest) return;
    const auto depth = y - surface(seed, x);
    if (depth < ore.from || depth >= ore.to) return;
    for (std::uint32_t step = 1; step <= ore.size; ++step) {
      if (x >= left && x < left + wide && y >= top && y < top + tall) {
        auto& tile = land.front[inner(x - left, y - top)];
        if (tile == Tile::earth || tile == Tile::stone || tile == Tile::granite) tile = ore.tile;
      }
      const auto way = below(roll(seed, ore.purpose, patchX, patchY, turn + step), 4);
      (way < 2 ? x : y) += way % 2 == 0 ? 1 : -1;
    }
  }

  void plant() {
    // Those just outside have leaves in here too
    for (std::int32_t column = -1; column <= wide; ++column) {
      const auto x = left + column;
      const auto rolled = roll(seed, Purpose::trees, x >> 3, 0);
      static_assert(grove == 1 << 3);
      if ((x & (grove - 1)) != below(rolled, wander)) continue;
      const auto high = groundAt(column);
      const auto tree = high - tallFrom(rolled << 32);
      for (auto y = tree; y < high; ++y) grow(column, y, Tile::trunk);
      for (const auto& leaf : crown) grow(column + leaf.across, tree + leaf.down, Tile::leaves);
      grow(column + fruiting.across, tree + fruiting.down, Tile::fruit);
      drop(column + fruiting.across, tree + fruiting.down);
    }
  }

  /** Wild grain, wherever there's no tree in the way */
  void sow() {
    static_assert(wildEvery == 1 << 6);
    for (std::int32_t column = 0; column < wide; ++column) {
      const auto x = left + column;
      const auto rolled = roll(seed, Purpose::wild, x >> 6, 0);
      const auto from = below(rolled, wildEvery - wildWide + 1);
      const auto into = (x & (wildEvery - 1)) - from;
      if (below(rolled << 32, 2) == 0 || into < 0 || into >= wildWide || std::abs(x) < wildFrom) continue;
      const auto y = groundAt(column) - 1;
      if (y >= top && y < top + tall && land.front[inner(column, y - top)] == Tile::air)
        grow(column, y, Tile::grain);
    }
  }

  /** Puts fruit on the ground under where it grows, if that's in the rectangle. There's always a crust to lie
   * on. */
  void drop(std::int32_t column, std::int32_t from) {
    const auto y = groundAt(column) - 1;
    if (column < 0 || column >= wide || y < top || y >= top + tall || from > y) return;
    land.fallen.push_back({left + column, y});
  }

  /** Puts part of a tree somewhere, if it's in the rectangle and above the ground */
  void grow(std::int32_t column, std::int32_t y, Tile tile) {
    if (column < 0 || column >= wide || y < top || y >= top + tall || y >= groundAt(column)) return;
    land.front[inner(column, y - top)] = tile;
  }
};

}

std::int32_t surface(std::uint64_t seed, std::int32_t x) {
  std::int64_t sum = 0;
  std::uint32_t turn = 0;
  for (const auto& [height, distance] : waves) {
    sum += std::int64_t{height} * (noise(seed, Purpose::hills, x, 0, distance, turn++) - one / 2);
  }
  return static_cast<std::int32_t>(sum >> 15);
}

std::int32_t shallowest(Tile what) {
  if (what == Tile::stone) return stoneDepth / 2;
  if (what == Tile::granite) return graniteDepth;
  const auto ore = std::ranges::find(ores, what, &Ore::tile);
  return ore == ores.end() ? 0 : ore->from;
}

Land generate(std::uint64_t seed, std::int32_t left, std::int32_t top, std::int32_t wide, std::int32_t tall) {
  return Generator(seed, left, top, wide, tall).make();
}

}
