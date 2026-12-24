#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace core {

/** What a tile is made of, in front or as the wall behind. Saves hold these: add to the end, and never
 * renumber. */
enum class Tile : std::uint8_t { air, earth, stone, coal, copper, iron, granite, trunk, bedrock };

struct Kind {
  std::string_view name;
  /** Can be stood on, and not walked through */
  bool solid;
};

/** Every kind of tile, in the order of their numbers */
inline constexpr std::array<Kind, 9> kinds{{{"air", false},
                                            {"earth", true},
                                            {"stone", true},
                                            {"coal", true},
                                            {"copper", true},
                                            {"iron", true},
                                            {"granite", true},
                                            {"trunk", false},
                                            {"bedrock", true}}};

constexpr const Kind& kind(Tile tile) { return kinds.at(static_cast<std::size_t>(tile)); }

}
