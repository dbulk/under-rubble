#pragma once

#include "tiles.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace core {

/** What someone digs with. Each better one comes after the one before it. Saves hold these. */
enum class Tool : std::uint8_t { hands, stone, copper, iron };

/** A tool, and how it's made. All of the numbers are first guesses, to be tuned by playing. */
struct ToolKind {
  std::string_view name;
  /** How long rock takes with it, in percent of what the tile says. It makes no difference to the rest. */
  std::uint32_t rockTime;
  /** How many tiles of rock it digs before it breaks */
  std::uint32_t uses;
  /** What it's made of, besides wood */
  Tile head;
  /** Whether it can only be made near a workbench */
  bool bench;
};

inline constexpr std::array<ToolKind, 4> tools{{{"hands", 500, 0, Tile::air, false},
                                                {"stone", 100, 40, Tile::stone, false},
                                                {"copper", 70, 100, Tile::copper, true},
                                                {"iron", 45, 250, Tile::iron, true}}};
inline constexpr std::uint32_t woodInTool = 2;
inline constexpr std::uint32_t headInTool = 3;
inline constexpr std::uint32_t woodInBench = 20;
inline constexpr std::int32_t benchReach = 4; // tiles from one, each way, that still count as near it
inline constexpr std::uint32_t crafting = 40; // ticks

constexpr const ToolKind& kind(Tool tool) { return tools.at(static_cast<std::size_t>(tool)); }
constexpr std::string_view nameOf(Tool tool) {
  const auto which = static_cast<std::size_t>(tool);
  return which < tools.size() ? tools.at(which).name : std::string_view{};
}
constexpr Tool lastOf(Tool) { return Tool::iron; }

/** How many ticks a tile takes to dig with a tool, or 0 if it can't be */
constexpr std::uint32_t ticksToDig(Tile tile, Tool with) {
  const auto& what = kind(tile);
  return what.rock ? std::max(what.digging * kind(with).rockTime / 100, 1U) : what.digging;
}

/** The best tool that could be made, with or without a workbench near, going by how many there are of a
 * material, or hands for none */
template <typename Count> constexpr Tool bestTool(const Count& count, bool bench) {
  if (count(Tile::trunk) < woodInTool) return Tool::hands;
  for (auto which = tools.size() - 1; which > 0; --which) {
    if (tools.at(which).bench && !bench) continue;
    if (count(tools.at(which).head) >= headInTool) return static_cast<Tool>(which);
  }
  return Tool::hands;
}

}
