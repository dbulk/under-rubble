#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace core {

/** What a tile is made of, in front or as the wall behind. Saves hold these: add to the end, and never
 * renumber. */
enum class Tile : std::uint8_t {
  air,
  earth,
  stone,
  coal,
  copper,
  iron,
  granite,
  trunk,
  bedrock,
  ladder,
  bench,
  leaves,
  sapling,
  planks
};

struct Kind {
  std::string_view name;
  /** Can be stood on, and not walked through */
  bool solid;
  /** How many ticks it takes to dig, with a stone pickaxe if it's rock, or 0 for what can't be */
  std::uint32_t digging;
  /** Can be climbed, stood on and held on to */
  bool climbs = false;
  /** Slow to dig by hand, and wears out a pickaxe */
  bool rock = false;
};

/** Every kind of tile, in the order of their numbers */
inline constexpr std::array<Kind, 14> kinds{{{"air", false, 0},
                                             {"earth", true, 6},
                                             {"stone", true, 18, false, true},
                                             {"coal", true, 18, false, true},
                                             {"copper", true, 24, false, true},
                                             {"iron", true, 36, false, true},
                                             {"granite", true, 60, false, true},
                                             {"trunk", false, 10},
                                             {"bedrock", true, 0},
                                             {"ladder", false, 3, true},
                                             {"bench", false, 10},
                                             {"leaves", false, 2},
                                             {"sapling", false, 2},
                                             {"planks", true, 10}}};

/** The last there is. Every enum in a save has one of these, so that loading can refuse any other number. */
constexpr Tile lastOf(Tile) { return static_cast<Tile>(kinds.size() - 1); }

constexpr const Kind& kind(Tile tile) { return kinds.at(static_cast<std::size_t>(tile)); }

/** Whether something can be put where this is, with nothing dug first. Leaves just make way. */
constexpr bool empty(Tile tile) { return tile == Tile::air || tile == Tile::leaves; }
/** Whether digging one gives anything to carry */
constexpr bool kept(Tile tile) { return !empty(tile); }

}
