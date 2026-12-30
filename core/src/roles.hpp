#pragma once

#include "goals.hpp"
#include "sim.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

// What people do of their own accord, once they've seen to their needs and have nothing they were told to do.
// Everything about a role is in its list below, and how anyone chooses is the same code for all of them, in
// roles.cpp. A new one is a list here, and a Role with its name in orders.hpp to give it by.

namespace core {

/** One thing that a role cares about: how to tell how much it's needed, and the goal that sees to it */
struct Care {
  enum class What : std::uint8_t {
    /** A bed for everyone */
    beds,
    /** Some of everything that's in the ground, and first what builders ask for */
    ores
  };
  What what;
  /** For beds, the goal for each floor of a tower, but for the one on the ground, and the one between two
   * towers. How big a floor is inside, and what it's made of. That has to be something they can get for
   * themselves, or they'd wait for others to bring it. */
  Job::Kind goal;
  Job::Kind ground;
  Job::Kind between;
  Size size;
  Tile material;
  /** How much it counts next to the others, as a percentage */
  std::uint32_t counts = 100;
};

namespace roles {
// The size is a first guess: room for a bed, the ladder up, and somewhere to stand
inline constexpr auto builder = std::to_array<Care>({{.what = Care::What::beds,
                                                      .goal = Job::Kind::home,
                                                      .ground = Job::Kind::hall,
                                                      .between = Job::Kind::stairs,
                                                      .size = {4, 3},
                                                      .material = Tile::earth}});
inline constexpr auto miner = std::to_array<Care>({{.what = Care::What::ores,
                                                    .goal = Job::Kind::tunnel,
                                                    .ground = Job::Kind::tunnel,
                                                    .between = Job::Kind::shaft,
                                                    .size = {1, 1},
                                                    .material = Tile::earth}});
}

/** Nothing for someone with no role, who is idle but for their needs */
constexpr std::span<const Care> caresOf(Role role) {
  switch (role) {
  case Role::none: return {};
  case Role::builder: return roles::builder;
  case Role::miner: return roles::miner;
  }
  return {};
}

/** Whether a role is to finish a goal of the society's that isn't as it should be, or to mend it. They do so
 * before they start on anything new. */
constexpr bool seesTo(Role role, Job::Kind goal) {
  switch (role) {
  case Role::none: return false;
  case Role::builder:
    return goal == Job::Kind::stairs || goal == Job::Kind::build || goal == Job::Kind::home ||
           goal == Job::Kind::hall;
  case Role::miner: return goal == Job::Kind::shaft || goal == Job::Kind::tunnel || goal == Job::Kind::steps;
  }
  return false;
}

static_assert([] {
  for (std::uint8_t i = 0; i <= static_cast<std::uint8_t>(lastOf(Role{})); ++i) {
    const auto possible = [](const Care& care) {
      return fits(care.goal, care.size) && !wantsOf(care.goal).empty() && kind(care.material).solid &&
             !kind(care.material).rock;
    };
    if (!std::ranges::all_of(caresOf(static_cast<Role>(i)), possible)) return false;
  }
  return true;
}());

}
