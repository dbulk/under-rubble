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
    /** Something solid all around but for the doorway: a floor, walls and a roof */
    closed,
    /** Nothing solid inside */
    open,
    /** A wall behind all of the inside */
    backed,
    /** No ladders left inside */
    bare,
    /** One of a thing, anywhere inside, or for a door in the doorway */
    has,
    /** Everything that another goal says, of the same room */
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
  /** Whether the goal can't do without it. If not, they try, but what the goal is part of goes on anyway. */
  bool needed = true;
};

/** What each goal is made of. A new one is a list here, and a kind of job and of order to ask for it by. */
namespace goals {
inline constexpr auto build =
    std::to_array<Want>({{.what = Want::What::closed},
                         {.what = Want::What::has, .thing = Tile::door},
                         {.what = Want::What::open},
                         {.what = Want::What::backed},
                         {.what = Want::What::bare, .then = true, .needed = false}});
inline constexpr auto home =
    std::to_array<Want>({{.what = Want::What::goal, .goal = Job::Kind::build},
                         {.what = Want::What::has, .thing = Tile::bed, .then = true},
                         {.what = Want::What::has, .thing = Tile::torch, .then = true}});
}

/** Nothing for a job that isn't a goal */
constexpr std::span<const Want> wantsOf(Job::Kind kind) {
  switch (kind) {
  case Job::Kind::build: return goals::build;
  case Job::Kind::home: return goals::home;
  default: return {};
  }
}

/** The goal that a kind of order gives, if it does */
constexpr std::optional<Job::Kind> goalFor(Order::Kind kind) {
  switch (kind) {
  case Order::Kind::build: return Job::Kind::build;
  case Order::Kind::home: return Job::Kind::home;
  default: return std::nullopt;
  }
}

/** Whether everything a goal wants has room in a size */
constexpr bool fits(Job::Kind goal, Size size) {
  return std::ranges::all_of(wantsOf(goal), [size](const Want& want) {
    if (want.what == Want::What::goal) return fits(want.goal, size);
    return kind(want.thing).wide <= size.wide && kind(want.thing).tall <= size.tall;
  });
}

}
