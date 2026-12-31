#pragma once

#include "sim.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace core {

/** Rows that are open over each step in a mine, so that people can go up to the next */
inline constexpr std::int32_t headroom = 3;

/** One thing that a goal says should be so, of the part it's for: its size, its openings and its material */
struct Want {
  enum class What : std::uint8_t {
    /** Something solid all around but for the doorways: a floor, walls and a roof, with a hatch wherever it
     * has one */
    closed,
    /** A door in each doorway */
    doored,
    /** Nothing solid inside */
    open,
    /** A wall behind all of the inside */
    backed,
    /** A ladder up to each hatch in the roof */
    laddered,
    /** A ladder all the way up it, and on through its openings */
    climbed,
    /** The same, from the top down, so that nobody digs further than they can climb back */
    sunk,
    /** A step down or up in each column, with room to walk, and a floor under it. With no difference in
     * height it's a level tunnel. */
    stepped,
    /** No ladders left inside, but for those */
    bare,
    /** One of a thing, anywhere inside */
    has,
    /** Everything that another goal says, of the same part */
    goal,
    /** Level earth under open sky, with nothing on it but what's planted */
    tilled,
    /** Nothing ripe left, once no more than half of it still grows */
    reaped,
    /** Something planted in each column, but not while a harvest is due, or it would hold up the harvest */
    sown
  };
  What what;
  /** For has */
  Tile thing = Tile::air;
  /** For goal */
  Job::Kind goal = Job::Kind::build;
  /** Whether it waits until everything before it in the list is so. The rest are seen to together, whichever
   * is nearest first. */
  bool then = false;
  /** Whether the goal can't do without it. If not, they try, but wait for nobody to bring what it takes, and
   * what the goal is part of goes on anyway. */
  bool needed = true;
};

/** What each goal is made of. A new one is a list here, and a kind of job. */
namespace goals {
inline constexpr auto build =
    std::to_array<Want>({{.what = Want::What::closed},
                         {.what = Want::What::doored},
                         {.what = Want::What::open},
                         {.what = Want::What::backed},
                         {.what = Want::What::laddered},
                         {.what = Want::What::bare, .then = true, .needed = false}});
inline constexpr auto home =
    std::to_array<Want>({{.what = Want::What::goal, .goal = Job::Kind::build},
                         {.what = Want::What::has, .thing = Tile::bed, .then = true},
                         {.what = Want::What::has, .thing = Tile::torch, .then = true, .needed = false}});
inline constexpr auto hall =
    std::to_array<Want>({{.what = Want::What::goal, .goal = Job::Kind::build},
                         {.what = Want::What::has, .thing = Tile::torch, .then = true, .needed = false}});
/** One floor's worth of a stairwell. It has no walls of its own, only those of the towers beside it. */
inline constexpr auto stairs = std::to_array<Want>({{.what = Want::What::climbed}});
/** The parts of a mine. Steps and tunnels differ only in their shape. */
inline constexpr auto shaft = std::to_array<Want>({{.what = Want::What::sunk}});
inline constexpr auto tunnel = std::to_array<Want>({{.what = Want::What::stepped}});
/** It's done while it grows, and isn't as it should be once it's ripe */
inline constexpr auto field = std::to_array<Want>({{.what = Want::What::tilled},
                                                   {.what = Want::What::reaped, .then = true},
                                                   {.what = Want::What::sown, .then = true}});
}

/** Nothing for a job that isn't a goal */
constexpr std::span<const Want> wantsOf(Job::Kind kind) {
  switch (kind) {
  case Job::Kind::build: return goals::build;
  case Job::Kind::home: return goals::home;
  case Job::Kind::hall: return goals::hall;
  case Job::Kind::stairs: return goals::stairs;
  case Job::Kind::shaft: return goals::shaft;
  case Job::Kind::tunnel:
  case Job::Kind::steps: return goals::tunnel;
  case Job::Kind::field: return goals::field;
  default: return {};
  }
}

/** Whether there's one of a thing in what a goal makes, once it's done */
constexpr bool provides(Job::Kind goal, Tile thing) {
  return std::ranges::any_of(wantsOf(goal), [thing](const Want& want) {
    return want.what == Want::What::goal ? provides(want.goal, thing)
                                         : want.what == Want::What::has && want.thing == thing;
  });
}

/** What each kind of order to build is made of: the goal for each floor, from the bottom up */
namespace floors {
inline constexpr std::array build{Job::Kind::build};
inline constexpr std::array home{Job::Kind::home};
inline constexpr std::array house{Job::Kind::hall, Job::Kind::home};
}

/** Nothing for an order that isn't to build something */
constexpr std::span<const Job::Kind> floorsOf(Order::Kind kind) {
  switch (kind) {
  case Order::Kind::build: return floors::build;
  case Order::Kind::home: return floors::home;
  case Order::Kind::house: return floors::house;
  default: return {};
  }
}

/** How tall one of so many floors is inside, from 0 at the bottom, with a row of tiles between each two. The
 * lower ones get any odd tiles. */
constexpr std::int32_t tallOf(std::int32_t floor, std::int32_t count, std::int32_t tall) {
  return (tall - floor) / count; // which leaves out the rows between them, and rounds up for the lower ones
}

/** Whether everything a goal wants has room in a size */
constexpr bool fits(Job::Kind goal, Size room) {
  return std::ranges::all_of(wantsOf(goal), [room](const Want& want) {
    if (want.what == Want::What::goal) return fits(want.goal, room);
    const auto& thing = kind(want.what == Want::What::doored ? Tile::door : want.thing);
    return thing.wide <= room.wide && thing.tall <= room.tall;
  });
}

/** The same for every floor of what an order is to build */
constexpr bool fits(Order::Kind order, Size size) {
  const auto goals = floorsOf(order);
  const auto count = static_cast<std::int32_t>(goals.size());
  const auto wide =
      count > 1 ? size.wide - 1 : size.wide; // as nothing else goes in the column with the hatch
  for (std::int32_t floor = 0; floor < count; ++floor) {
    if (!fits(goals[static_cast<std::size_t>(floor)], {wide, tallOf(floor, count, size.tall)})) return false;
  }
  return true;
}

}
