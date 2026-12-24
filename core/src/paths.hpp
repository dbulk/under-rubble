#pragma once

#include "world.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <optional>
#include <vector>

namespace core {

/** Which tile, with y going down */
struct Point {
  std::int32_t x = 0;
  std::int32_t y = 0;
  bool operator==(const Point&) const = default;
};

inline constexpr std::uint32_t walking = 3; // ticks a tile
inline constexpr std::uint32_t falling = 1;
inline constexpr std::uint32_t placing = 3; // ticks
/** The furthest anyone can see, in tiles, so that a search can't run out of room. What a look costs goes up
 * with the square of how far it is. */
inline constexpr std::int32_t furthestSight = 64;

/** Whether someone here stays up */
bool stands(World& world, Point at);

/** The few moves there are from a tile. Not a vector, as a search makes one for every tile it looks at. */
class Moves {
public:
  void add(Point to) { found.at(count++) = to; }
  [[nodiscard]] const Point* begin() const { return found.data(); }
  [[nodiscard]] const Point* end() const { return std::next(found.data(), count); }

private:
  std::array<Point, 2> found{};
  std::uint8_t count = 0;
};

/** Every single move there is from a tile: along, or up or down a step. With nothing underfoot, the only way
 * is down. */
Moves moves(World& world, Point from);

/** Whether someone standing here can dig a tile, which is one next to them, and not around a closed corner */
bool reaches(World& world, Point from, Point target);

/** The tile to dig first when a target is next to them, but around a closed corner */
std::optional<Point> closedCorner(World& world, Point from, Point target);

/** The next tile to dig before taking a step of a tunnel, or rising a tile, if there is one */
std::optional<Point> inTheWay(World& world, Point from, Point to);

/** Roughly how many steps are left. Up counts for more, as it takes room along the way, and what's too steep
 * for steps straight there for a little more again. */
std::uint32_t stepsLeft(Point from, Point target);

/** What someone has to make a way with, and what it's for */
struct Means {
  /** How many ticks it takes to dig what's somewhere, or 0 if it can't be */
  std::function<std::uint32_t(Point)> digging;
  /** Whether a tile can be placed somewhere, once it's empty */
  std::function<bool(Point)> fills;
  /** How many tiles they have to place */
  std::uint32_t tiles;
  /** Whether somewhere is as far as they need to go */
  std::function<bool(Point)> willDo;
  /** Where what they can see ends, only somewhere with fewer steps left than this is worth going to. Or else
   * they go to whatever is closest in sight. */
  std::uint32_t within = UINT32_MAX;
  /** Whether going through the target on the way down will do. If not, they fall on past it. */
  bool passing = true;
};

/** Looks for ways. It keeps nothing from one search to the next but the room they take. */
class Search {
public:
  /**
   * The shortest way to the nearest tile that will do, last move first, so that taking one is a pop_back.
   * It's empty when already there, and nothing when there's no way. It looks no further than a little way
   * around the start and the target, and at a limited number of tiles, so the same search always gives up at
   * the same point.
   */
  std::optional<std::vector<Point>> find(World& world, Point from, Point target,
                                         const std::function<bool(Point)>& willDo);

  /**
   * The start of a way to a target by digging and placing, from what can be seen within so many tiles, last
   * move first. It goes to somewhere that will do, or part of the way to wherever in sight looks best. They
   * may not be able to walk back. A move straight up is made by placing a tile where they stand, and one
   * along to where there's no floor, without the fall after it, by placing the floor. Nothing if there's
   * nowhere to go.
   */
  std::optional<std::vector<Point>> ahead(World& world, Point from, Point target, std::int32_t sight,
                                          const Means& means);

private:
  struct Seen {
    Point at;
    /** Where in `seen` it was come to from */
    std::uint32_t before;
  };
  /** Every tile come to so far, in order */
  std::vector<Seen> seen;
  /** Where each tile is in `seen`, plus one, or 0 for none, at the first free slot from where it hashes to */
  std::vector<std::uint32_t> slots;

  // For ahead() alone: how many ticks it takes to get to each place in `seen`, how many tiles they'd have
  // left to place by then, and which to look at next
  struct Next {
    /** About how many ticks to the target, through here */
    std::uint32_t estimate;
    std::uint32_t place;
  };
  std::vector<std::uint32_t> costs;
  std::vector<std::uint32_t> spares;
  std::vector<Next> queue;

  static constexpr std::size_t most = 1 << 15; // tiles to look at
  // Each tile looked at adds two at most, and ahead() sees far fewer, so this is never more than half full
  static constexpr std::size_t slotCount = 4 * most;

  /** The slot that a tile has, or would get */
  [[nodiscard]] std::size_t slotOf(Point at) const;
  void visit(Point at, std::uint32_t before);
  /** Empties only the slots that were used, which for most searches are few */
  void clear();
};

}
