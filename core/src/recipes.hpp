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
  Tile from;
  std::uint32_t needs;
};

/** Every recipe, in any order. RECIPES in src/core.ts has to list what they make, in the same order, which
 * test/wasm.test.ts checks. The numbers are first guesses. The smallest tree is enough for a slotful of
 * ladders. */
inline constexpr auto recipes =
    std::to_array<Recipe>({{.makes = Tile::ladder, .count = 10, .from = Tile::trunk, .needs = 3},
                           {.makes = Tile::planks, .count = 10, .from = Tile::trunk, .needs = 3},
                           {.makes = Tile::bench, .count = 1, .from = Tile::trunk, .needs = woodInBench}});

/** Null for what can't be made */
constexpr const Recipe* recipeFor(Tile what) {
  for (const auto& recipe : recipes) {
    if (recipe.makes == what) return &recipe;
  }
  return nullptr;
}

}
