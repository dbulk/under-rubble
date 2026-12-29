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
  /** A fruit that was planted. It's never carried: dug up, it's a fruit again. */
  sapling,
  planks,
  // Things, which are never in a tile. See Thing in chunk.hpp.
  door,
  bed,
  torch,
  // Tiles again
  hatch,
  /** As a tile it's a ripe one in the crown of a tree. It's also what people carry, eat and plant. */
  fruit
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
  /** How many tiles it takes up, for a thing that's put in the world over empty tiles, or 0 for a tile */
  std::int32_t wide = 0;
  std::int32_t tall = 0;
};

/** Every kind of tile, in the order of their numbers */
inline constexpr std::array<Kind, 19> kinds{{{"air", false, 0},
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
                                             {"planks", true, 10},
                                             {"door", false, 10, false, false, 1, 2},
                                             {"bed", false, 10, false, false, 2, 1},
                                             {"torch", false, 2, false, false, 1, 1},
                                             {"hatch", false, 10, true},
                                             {"fruit", false, 2}}};

/** The last there is. Every enum in a save has one of these, so that loading can refuse any other number. */
constexpr Tile lastOf(Tile) { return static_cast<Tile>(kinds.size() - 1); }

constexpr const Kind& kind(Tile tile) { return kinds.at(static_cast<std::size_t>(tile)); }

/** Whether it's a thing, and not what a tile is made of */
constexpr bool isThing(Tile what) { return kind(what).wide > 0; }

/** Whether it's part of the crown of a tree */
constexpr bool leafy(Tile tile) { return tile == Tile::leaves || tile == Tile::fruit; }
/** Whether something can be put where this is, with nothing dug first. Leaves just make way. */
constexpr bool empty(Tile tile) { return tile == Tile::air || leafy(tile); }
/** Whether loose things can lie on it, and not in it. Anything else they fall through. */
constexpr bool bears(Tile tile) { return kind(tile).solid || tile == Tile::hatch; }
/** Whether it's in the ground from the start, and can be dug out of it */
constexpr bool inGround(Tile what) { return what == Tile::earth || kind(what).rock; }
/** Whether digging one gives anything to carry */
constexpr bool kept(Tile tile) { return !empty(tile); }
/** And what that is */
constexpr Tile givenBy(Tile tile) { return tile == Tile::sapling ? Tile::fruit : tile; }

}
