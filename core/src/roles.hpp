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
    ores,
    /** Fields enough to feed everyone, and some more */
    food,
    /** As many trees near the chest as the land began with. They only plant them, so it takes no goal. */
    trees
  };
  What what;
  /** For beds, the goal for each floor of a tower, but for the one on the ground, and the one between two
   * towers. For the rest they're all the same kind of thing. How big one is inside, at least and at most,
   * which differs from place to place. */
  Job::Kind goal = Job::Kind::place;
  Job::Kind ground = Job::Kind::place;
  Job::Kind between = Job::Kind::place;
  Size smallest{};
  Size largest{};
  /** What it's made of, of which a tower is as likely to be any. What only a miner brings is used only when
   * there's enough of it in the chest, and otherwise the first, which they have to be able to get for
   * themselves. */
  std::array<Tile, 3> materials{};
  /** How much it counts next to the others, as a percentage */
  std::uint32_t counts = 100;
};

namespace roles {
// Dave chose the sizes. The smallest has room for a bed and the ladder up.
inline constexpr auto builder =
    std::to_array<Care>({{.what = Care::What::beds,
                          .goal = Job::Kind::home,
                          .ground = Job::Kind::hall,
                          .between = Job::Kind::stairs,
                          .smallest = {3, 3},
                          .largest = {7, 4},
                          .materials = {Tile::earth, Tile::stone, Tile::planks}}});
inline constexpr auto miner = std::to_array<Care>({{.what = Care::What::ores,
                                                    .goal = Job::Kind::tunnel,
                                                    .ground = Job::Kind::tunnel,
                                                    .between = Job::Kind::shaft,
                                                    .smallest = {1, 1},
                                                    .largest = {1, 1},
                                                    .materials = {Tile::earth, Tile::earth, Tile::earth}}});
// Dave chose how wide a field is, and that food always comes before trees, which is why it counts for so much
// more
inline constexpr auto farmer = std::to_array<Care>({{.what = Care::What::food,
                                                     .goal = Job::Kind::field,
                                                     .ground = Job::Kind::field,
                                                     .between = Job::Kind::field,
                                                     .smallest = {4, 1},
                                                     .largest = {8, 1},
                                                     .materials = {Tile::grain, Tile::grain, Tile::grain},
                                                     .counts = 100'000},
                                                    {.what = Care::What::trees, .counts = 1}});
}

/** Nothing for someone with no role, who is idle but for their needs */
constexpr std::span<const Care> caresOf(Role role) {
  switch (role) {
  case Role::none: return {};
  case Role::builder: return roles::builder;
  case Role::miner: return roles::miner;
  case Role::farmer: return roles::farmer;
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
  case Role::farmer: return goal == Job::Kind::field;
  }
  return false;
}

static_assert([] {
  for (std::uint8_t i = 0; i <= static_cast<std::uint8_t>(lastOf(Role{})); ++i) {
    const auto possible = [](const Care& care) {
      if (care.what == Care::What::trees) return true;
      return fits(care.goal, care.smallest) && care.smallest.wide <= care.largest.wide &&
             care.smallest.tall <= care.largest.tall && !wantsOf(care.goal).empty() &&
             std::ranges::all_of(care.materials,
                                 [](Tile what) { return kind(what).solid || isSeed(what); }) &&
             !kind(care.materials.front()).rock;
    };
    if (!std::ranges::all_of(caresOf(static_cast<Role>(i)), possible)) return false;
  }
  return true;
}());

}
