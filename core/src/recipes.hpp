#pragma once

#include "tiles.hpp"
#include "tools.hpp"

#include <array>
#include <cstdint>

namespace core {

/** Something made to carry and place, wherever someone is, out of what's on them. Pickaxes are in tools.hpp,
 * as they're held and not placed. */
struct Recipe {
  Tile makes;
  /** How many each time */
  std::uint32_t count;
  struct Part {
    Tile what;
    /** 0 for a part it doesn't have */
    std::uint32_t needs;
  };
  /** What it's made from, all of them different */
  std::array<Part, 2> from;
};

/** Every recipe, in any order. RECIPES in src/core.ts has to list what they make, in the same order, which
 * test/wasm.test.ts checks. The numbers are first guesses. The smallest tree is enough for a slotful of
 * ladders. */
inline constexpr auto recipes =
    std::to_array<Recipe>({{.makes = Tile::ladder, .count = 10, .from = {{{Tile::trunk, 3}}}},
                           {.makes = Tile::planks, .count = 10, .from = {{{Tile::trunk, 3}}}},
                           {.makes = Tile::bench, .count = 1, .from = {{{Tile::trunk, woodInBench}}}},
                           {.makes = Tile::door, .count = 1, .from = {{{Tile::planks, 6}}}},
                           {.makes = Tile::bed, .count = 1, .from = {{{Tile::planks, 10}}}},
                           {.makes = Tile::torch, .count = 4, .from = {{{Tile::trunk, 1}, {Tile::coal, 1}}}},
                           {.makes = Tile::hatch, .count = 1, .from = {{{Tile::planks, 4}}}}});

/** Null for what can't be made */
constexpr const Recipe* recipeFor(Tile what) {
  for (const auto& recipe : recipes) {
    if (recipe.makes == what) return &recipe;
  }
  return nullptr;
}

}
