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
    /** Where some of a thing lies on the ground, each of which is for one of them */
    lying,
    /** At the main chest, if some of a thing is in it, each of which is for one of them too */
    chest,
    /** Wherever they are, out of what they carry */
    carried,
    /** Wherever they are */
    anywhere
  };
  std::string_view name;
  Where where;
  /** For all but indoors and anywhere */
  Tile thing = Tile::air;
  /** For thing, whether it only counts in a home, or anything else that was finished as a goal */
  bool housed = false;
  /** For carried, how many they like to have on them when they set off to work */
  std::uint32_t packs = 0;
  /** Whether it's gone once someone has had it. They have all of it at once, and nothing if they stop before
   * the end, and then it's still there. */
  bool usedUp = false;
  /** How much of the need goes in each tick of it */
  std::uint32_t eases;
  /** How much is left at best */
  std::uint32_t downTo;

  /** Whether it's had in some place, which others may want too, and not wherever they are */
  [[nodiscard]] constexpr bool isPlace() const { return where != Where::carried && where != Where::anywhere; }
};

/** How much there is of a need goes up by 1 in each tick. */
struct NeedKind {
  std::string_view name;
  /** From here on they put off whatever they're doing, to see to it */
  std::uint32_t presses;
  /** Work gets no slower than at this much, and for one that doesn't kill, this is as bad as it gets */
  std::uint32_t most;
  /** They die of it at this much, or never for 0 */
  std::uint32_t kills = 0;
  /** Work takes longer from here on, up to so many percent longer at the most there can be */
  std::uint32_t slowsFrom;
  std::uint32_t slowest;
  /** The best first, and of those that are as good, the one they'd sooner use up. If the last can be done
   * anywhere, nobody is ever without one. If not, there has to be one that lies on the ground, which they go
   * and look for. */
  std::span<const Way> ways;

  [[nodiscard]] constexpr bool anywhere() const { return ways.back().where == Way::Where::anywhere; }
  /** As high as it goes */
  [[nodiscard]] constexpr std::uint32_t top() const { return std::max(most, kills); }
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
// First guesses too. A meal takes about 8 seconds, and doesn't fill anyone up: after fruit they're hungry
// again in two and a half minutes, and after grain in 5. It's as good wherever it was. With none on them, in
// the chest or in sight they go and look for some.
inline constexpr auto food = std::to_array<Way>({
    {.name = "grain",
     .where = Way::Where::lying,
     .thing = Tile::grain,
     .usedUp = true,
     .eases = 40,
     .downTo = 3000},
    {.name = "chest-grain",
     .where = Way::Where::chest,
     .thing = Tile::grain,
     .usedUp = true,
     .eases = 40,
     .downTo = 3000},
    {.name = "bag-grain",
     .where = Way::Where::carried,
     .thing = Tile::grain,
     .packs = 10,
     .usedUp = true,
     .eases = 40,
     .downTo = 3000},
    {.name = "fruit",
     .where = Way::Where::lying,
     .thing = Tile::fruit,
     .usedUp = true,
     .eases = 20,
     .downTo = 6000},
    {.name = "chest-fruit",
     .where = Way::Where::chest,
     .thing = Tile::fruit,
     .usedUp = true,
     .eases = 20,
     .downTo = 6000},
    {.name = "bag-fruit",
     .where = Way::Where::carried,
     .thing = Tile::fruit,
     .packs = 10, // a full slot for now, but slots will hold more
     .usedUp = true,
     .eases = 20,
     .downTo = 6000},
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
     .kills = 18'000, // 10 minutes after a meal, with which a colony that's run badly does die out
     .slowsFrom = 4500,
     .slowest = 150,
     .ways = ways::food},
});

static_assert(std::ranges::all_of(needs, [](const NeedKind& need) {
  // So that seeing to it always helps, and there's always a way, or one to look for
  return need.slowsFrom < need.most && need.presses <= need.most &&
         (need.kills == 0 || need.kills > need.presses) && !need.ways.empty() &&
         need.ways.size() <= std::numeric_limits<std::uint8_t>::max() &&
         (need.anywhere() || std::ranges::contains(need.ways, Way::Where::lying, &Way::where)) &&
         std::ranges::all_of(
             need.ways,
             [&need](const Way& way) {
               const bool none = way.where == Way::Where::indoors || way.where == Way::Where::anywhere;
               return way.eases > 0 && way.downTo < need.presses && none == (way.thing == Tile::air) &&
                      (way.where == Way::Where::thing) == isThing(way.thing) &&
                      (way.where == Way::Where::carried) == (way.packs > 0);
             });
}));

constexpr const NeedKind& kind(Need need) { return needs.at(static_cast<std::size_t>(need)); }

/** How much someone has of a need. It's how much there was at some tick, and so costs nothing as it grows. */
struct Level {
  std::uint32_t was = 0;
  std::uint64_t tick = 0;
  /** The tick from which they look for a way to meet it again, as they could get to none */
  std::uint64_t next = 0;

  void fields(this auto& self, auto& visit) { visit(self.was, self.tick, self.next); }
};

/** One for each need, in the same order */
struct Levels {
  std::array<Level, needs.size()> each{};

  [[nodiscard]] std::uint32_t of(Need need, std::uint64_t now) const {
    const auto& level = each.at(static_cast<std::size_t>(need));
    return level.was + static_cast<std::uint32_t>(
                           std::min<std::uint64_t>(kind(need).top() - level.was, now - level.tick));
  }
  void set(Need need, std::uint32_t level, std::uint64_t now) {
    auto& mine = each.at(static_cast<std::size_t>(need));
    mine.was = level;
    mine.tick = now;
  }
  void waitUntil(Need need, std::uint64_t tick) { each.at(static_cast<std::size_t>(need)).next = tick; }
  [[nodiscard]] bool waits(Need need, std::uint64_t now) const {
    return each.at(static_cast<std::size_t>(need)).next > now;
  }
  /** Whether they've died of one */
  [[nodiscard]] bool kill(std::uint64_t now) const {
    for (std::size_t i = 0; i < needs.size(); ++i) {
      const auto kills = needs.at(i).kills;
      if (kills > 0 && of(static_cast<Need>(i), now) >= kills) return true;
    }
    return false;
  }
  /** How many percent longer work takes them, for all of their needs together */
  [[nodiscard]] std::uint32_t slower(std::uint64_t now) const {
    std::uint32_t sum = 0;
    for (std::size_t i = 0; i < needs.size(); ++i) {
      const auto& need = needs.at(i);
      const auto level = std::min(of(static_cast<Need>(i), now), need.most);
      if (level > need.slowsFrom)
        sum += (level - need.slowsFrom) * need.slowest / (need.most - need.slowsFrom);
    }
    return sum;
  }

  void fields(this auto& self, auto& visit) { visit(self.each); }
};

}
