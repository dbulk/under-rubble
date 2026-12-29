#pragma once

#include "tiles.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>

// What people need for themselves, whatever they've been told to do. Everything about a need is in its entry
// in the list below, and how anyone sees to one is the same code for all of them, in needs.cpp. A new one is
// an entry here, and a kind of job to meet it by, which actionFor() in sim.hpp names.

namespace core {

/** Saves hold these, as a place in a list: add to the end */
enum class Need : std::uint8_t { tiredness, hunger };

/** One way of meeting a need */
struct Way {
  enum class Where : std::uint8_t {
    /** Where one of a thing is, which only one can use at a time */
    thing,
    /** On the floor of a home, or anything else that was finished as a goal. Each takes a tile of it. */
    indoors,
    /** At the foot of a tree with fruit on it, which is for one of them */
    tree,
    /** Wherever they are */
    anywhere
  };
  std::string_view name;
  Where where;
  /** For thing, and whether it only counts in a home, or anything else that was finished as a goal */
  Tile thing = Tile::air;
  bool housed = false;
  /** Whether it's gone once someone has had it. They have all of it at once, and nothing if they stop before
   * the end, and then it's still there. */
  bool usedUp = false;
  /** How much of the need goes in each tick of it */
  std::uint32_t eases;
  /** How much is left at best */
  std::uint32_t downTo;
};

/** How much there is of a need goes up by 1 in each tick. */
struct NeedKind {
  std::string_view name;
  /** From here on they put off whatever they're doing, to see to it */
  std::uint32_t presses;
  /** It gets no worse than this */
  std::uint32_t most;
  /** Work takes longer from here on, up to so many percent longer at the most there can be */
  std::uint32_t slowsFrom;
  std::uint32_t slowest;
  /** The best first. The last can be done anywhere, so that nobody is ever without one. */
  std::span<const Way> ways;
};

namespace ways {
// First guesses. Each takes about a minute. A bed in a house leaves them rested, and they're back in it after
// 11. On the ground they sleep half as well, and are tired again in half the time.
inline constexpr auto sleep = std::to_array<Way>({
    {.name = "house-bed",
     .where = Way::Where::thing,
     .thing = Tile::bed,
     .housed = true,
     .eases = 10,
     .downTo = 0},
    {.name = "bed", .where = Way::Where::thing, .thing = Tile::bed, .eases = 8, .downTo = 1500},
    {.name = "house", .where = Way::Where::indoors, .eases = 7, .downTo = 3000},
    {.name = "ground", .where = Way::Where::anywhere, .eases = 5, .downTo = 6000},
});
// First guesses too. Fruit takes about 15 seconds and grubs over 20, and neither fills anyone up. Fruit is
// worth going about 50 tiles for, so whoever is deep down makes do with grubs.
inline constexpr auto food = std::to_array<Way>({
    {.name = "fruit", .where = Way::Where::tree, .usedUp = true, .eases = 20, .downTo = 3000},
    {.name = "grubs", .where = Way::Where::anywhere, .eases = 10, .downTo = 4500},
});
}

/** Every need, in the order of their numbers. NEEDS in src/core.ts has to say the same, which
 * test/wasm.test.ts checks. */
inline constexpr auto needs = std::to_array<NeedKind>({
    {.name = "tiredness",
     .presses = 12'000,
     .most = 24'000,
     .slowsFrom = 6000,
     .slowest = 150,
     .ways = ways::sleep},
    {.name = "hunger",
     .presses = 9000,
     .most = 18'000,
     .slowsFrom = 4500,
     .slowest = 150,
     .ways = ways::food},
});

static_assert(std::ranges::all_of(needs, [](const NeedKind& need) {
  // So that seeing to it always helps, and there's always a way
  return need.slowsFrom < need.most && need.presses <= need.most && !need.ways.empty() &&
         need.ways.size() <= std::numeric_limits<std::uint8_t>::max() &&
         need.ways.back().where == Way::Where::anywhere &&
         std::ranges::all_of(
             need.ways,
             [&need](const Way& way) {
               return way.eases > 0 && way.downTo < need.presses &&
                      (way.where == Way::Where::thing) == isThing(way.thing);
             });
}));

constexpr const NeedKind& kind(Need need) { return needs.at(static_cast<std::size_t>(need)); }

/** How much someone has of a need. It's how much there was at some tick, and so costs nothing as it grows. */
struct Level {
  std::uint32_t was = 0;
  std::uint64_t tick = 0;

  void fields(this auto& self, auto& visit) { visit(self.was, self.tick); }
};

/** One for each need, in the same order */
struct Levels {
  std::array<Level, needs.size()> each{};

  [[nodiscard]] std::uint32_t of(Need need, std::uint64_t now) const {
    const auto& level = each.at(static_cast<std::size_t>(need));
    return level.was +
           static_cast<std::uint32_t>(std::min<std::uint64_t>(kind(need).most - level.was, now - level.tick));
  }
  void set(Need need, std::uint32_t level, std::uint64_t now) {
    each.at(static_cast<std::size_t>(need)) = {.was = level, .tick = now};
  }
  /** How many percent longer work takes them, for all of their needs together */
  [[nodiscard]] std::uint32_t slower(std::uint64_t now) const {
    std::uint32_t sum = 0;
    for (std::size_t i = 0; i < needs.size(); ++i) {
      const auto& need = needs.at(i);
      const auto level = of(static_cast<Need>(i), now);
      if (level > need.slowsFrom)
        sum += (level - need.slowsFrom) * need.slowest / (need.most - need.slowsFrom);
    }
    return sum;
  }

  void fields(this auto& self, auto& visit) { visit(self.each); }
};

}
