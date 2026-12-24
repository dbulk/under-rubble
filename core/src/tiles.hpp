#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace core {

/** What a tile is made of, in front or as the wall behind. Saves hold these: add to the end, and never
 * renumber. */
enum class Tile : std::uint8_t { air, earth, stone, coal, copper, iron, granite, trunk, bedrock, ladder };

struct Kind {
  std::string_view name;
  /** Can be stood on, and not walked through */
  bool solid;
  /** How many ticks it takes to dig, or 0 for what can't be */
  std::uint32_t digging;
  /** Can be climbed, stood on and held on to */
  bool climbs = false;
};

/** Every kind of tile, in the order of their numbers */
inline constexpr std::array<Kind, 10> kinds{{{"air", false, 0},
                                             {"earth", true, 6},
                                             {"stone", true, 18},
                                             {"coal", true, 18},
                                             {"copper", true, 24},
                                             {"iron", true, 36},
                                             {"granite", true, 60},
                                             {"trunk", false, 10},
                                             {"bedrock", true, 0},
                                             {"ladder", false, 3, true}}};

constexpr const Kind& kind(Tile tile) { return kinds.at(static_cast<std::size_t>(tile)); }

}
