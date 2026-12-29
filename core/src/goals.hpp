#pragma once

#include "sim.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace core {

/** One thing that a goal says should be so, of the room it's for: the size and the material that it was
 * ordered with */
struct Want {
  enum class What : std::uint8_t {
    /** Something solid all around but for the doorway: a floor, walls and a roof, with a hatch where there's
     * a way to another floor */
    closed,
    /** Nothing solid inside */
    open,
    /** A wall behind all of the inside */
    backed,
    /** A ladder up to the hatch, if there's a floor above */
    laddered,
    /** No ladders left inside, but for that one */
    bare,
    /** One of a thing, anywhere inside, or for a door in the doorway, if there's no floor below */
    has,
    /** Everything that another goal says, of the same room or floor */
    goal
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
  /** For a house, which floor it's about, from 0 at the bottom */
  std::int32_t floor = 0;
};

/** What each goal is made of. A new one is a list here, and a kind of job and of order to ask for it by. */
namespace goals {
inline constexpr auto build =
    std::to_array<Want>({{.what = Want::What::closed},
                         {.what = Want::What::has, .thing = Tile::door},
                         {.what = Want::What::open},
                         {.what = Want::What::backed},
                         {.what = Want::What::laddered},
                         {.what = Want::What::bare, .then = true, .needed = false}});
inline constexpr auto home =
    std::to_array<Want>({{.what = Want::What::goal, .goal = Job::Kind::build},
                         {.what = Want::What::has, .thing = Tile::bed, .then = true},
                         {.what = Want::What::has, .thing = Tile::torch, .then = true, .needed = false}});
inline constexpr auto house = std::to_array<Want>(
    {{.what = Want::What::goal, .goal = Job::Kind::build, .floor = 0},
     {.what = Want::What::goal, .goal = Job::Kind::home, .then = true, .floor = 1},
     {.what = Want::What::has, .thing = Tile::torch, .then = true, .needed = false, .floor = 0}});
}

/** Nothing for a job that isn't a goal */
constexpr std::span<const Want> wantsOf(Job::Kind kind) {
  switch (kind) {
  case Job::Kind::build: return goals::build;
  case Job::Kind::home: return goals::home;
  case Job::Kind::house: return goals::house;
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

/** The goal that a kind of order gives, if it does */
constexpr std::optional<Job::Kind> goalFor(Order::Kind kind) {
  switch (kind) {
  case Order::Kind::build: return Job::Kind::build;
  case Order::Kind::home: return Job::Kind::home;
  case Order::Kind::house: return Job::Kind::house;
  default: return std::nullopt;
  }
}

/** How tall a floor of a house is inside, with a row of tiles between the two */
constexpr std::int32_t tallOf(std::int32_t floor, std::int32_t house) {
  return floor == 0 ? house / 2 : house - 1 - house / 2;
}

/** Whether everything a goal wants has room in a size */
constexpr bool fits(Job::Kind goal, Size size) {
  return std::ranges::all_of(wantsOf(goal), [goal, size](const Want& want) {
    // Nothing else goes in the column with the hatch
    const auto room = goal == Job::Kind::house ? Size{size.wide - 1, tallOf(want.floor, size.tall)} : size;
    if (want.what == Want::What::goal) return fits(want.goal, room);
    return kind(want.thing).wide <= room.wide && kind(want.thing).tall <= room.tall;
  });
}

}
