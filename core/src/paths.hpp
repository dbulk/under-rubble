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

inline constexpr std::uint32_t walking = 3; // ticks a tile
inline constexpr std::uint32_t falling = 1;
inline constexpr std::uint32_t placing = 3; // ticks
/** Up a bare wall, ten times what a ladder takes, so that ladders are well worth building. Dave chose it. */
inline constexpr std::uint32_t scaling = 30;
/** The furthest anyone can see, in tiles, so that a search can't run out of room. What a look costs goes up
 * with the square of how far it is. */
inline constexpr std::int32_t furthestSight = 64;

/** How a step is made. Nothing else says so: where it goes isn't enough to tell, and what's there may have
 * changed since it was planned. On a way they make, whatever is in the way of any of them is dug first. Saves
 * hold these. */
enum class How : std::uint8_t {
  /** Along, onto a floor. On a way they make, they place one if there's none by then. */
  walk,
  /** Along and up one, onto the tile beside them */
  up,
  /** Along, to go down from there, so it needs no floor */
  drop,
  /** Straight down */
  fall,
  /** Straight up, by placing a tile where they stand */
  rise,
  /** Along, onto a floor that they place first */
  bridge,
  /** Straight up or down a ladder that's there */
  climb,
  /** Straight up, by placing a ladder where they stand and climbing it */
  ladder,
  /** Straight up a bare wall, very slowly. They can't stop until they're somewhere to stand. */
  scale
};
constexpr How lastOf(How) { return How::scale; }

/** One step of a way */
struct Step {
  /** Where it goes */
  Point at;
  How how = How::walk;
  bool operator==(const Step&) const = default;
  void fields(this auto& self, auto& visit) { visit(self.at, self.how); }
};

// What can be walked through and stood on. Every way, open or made, goes by these.
/** Whether a tile has to be dug before anyone can be in it */
bool blocked(World& world, Point at);
/** Whether there's a ladder here, or a hatch, which is climbed through like one */
bool climbs(World& world, Point at);
/** Whether someone here stays up, on the ground, on a ladder or on top of one. Without ladders it's as if
 * there were none. */
bool stands(World& world, Point at, bool ladders = true);

/** Whether someone can hold on here to climb with no ladder, by something solid right beside them */
bool grips(World& world, Point at);

/** The few moves there are from a tile. Not a vector, as a search makes one for every tile it looks at. */
class Moves {
public:
  void add(Step to) { found.at(count++) = to; }
  [[nodiscard]] const Step* begin() const { return found.data(); }
  [[nodiscard]] const Step* end() const { return std::next(found.data(), count); }

private:
  std::array<Step, 4> found{};
  std::uint8_t count = 0;
};

/** Every single move there is from a tile: along, up a step, or up or down a ladder. With nothing to stand
 * on, the only way is down. */
Moves moves(World& world, Point from, bool ladders = true);

/** Whether someone standing here can dig a tile, which is one next to them, and not around a closed corner */
bool reaches(World& world, Point from, Point target);

/** The tile to dig first when a target is next to them, but around a closed corner */
std::optional<Point> closedCorner(World& world, Point from, Point target);

/** The next tile to dig before taking a step, if there is one */
std::optional<Point> inTheWay(World& world, Point from, Step step);

/** Whether a step of its kind goes from one tile to the other */
bool follows(Point from, Step step);

/** Whether someone on a bare wall can take a step, further up it or off it at the top */
bool climbsOn(World& world, Point from, Step step);

/** Roughly how many steps are left. Up counts for more, as it takes room along the way, and what's too steep
 * for steps straight there for a little more again. */
std::uint32_t stepsLeft(Point from, Point target);

/** Whether a target is further than anyone looks for a whole way to */
bool tooFar(Point from, Point target);

/** What someone has to make a way with, and what it's for */
struct Means {
  /** How many ticks it takes to dig what's somewhere, or 0 if it can't be */
  std::function<std::uint32_t(Point)> digging;
  /** Whether a tile can be placed somewhere, once it's empty */
  std::function<bool(Point)> fills;
  /** How many tiles they have to place */
  std::uint32_t tiles;
  /** How many ladders they have, and whether one can go somewhere, once it's empty */
  std::uint32_t ladders;
  std::function<bool(Point)> hangs;
  /** Whether somewhere is as far as they need to go */
  std::function<bool(Point)> willDo;
  /** Where what they can see ends, only somewhere with fewer steps left than this is worth going to. Or else
   * they go to whatever is closest in sight. */
  std::uint32_t within = UINT32_MAX;
  /** Whether going through the target on the way down will do. If not, they fall on past it. */
  bool passing = true;
  /** For mend(), whether to go up bare walls. It doesn't know if digging would be quicker, as ahead() does,
   * so it's only for where they don't dig. */
  bool scales = false;
};

/** Looks for ways. It keeps nothing from one search to the next but the room they take. */
class Search {
public:
  /** Where to go when there's no way: wherever can be got to with the fewest steps left, if that's fewer than
   * `within`. The way there is left empty if there's nowhere. */
  struct Closest {
    std::uint32_t within;
    std::vector<Step> path{};
  };

  /**
   * The shortest way to the nearest tile that will do, last move first, so that taking one is a pop_back.
   * It's empty when already there, and nothing when there's no way. It looks no further than a little way
   * around the start and the target, and at a limited number of tiles, so the same search always gives up at
   * the same point. Without ladders it goes as if there were none. With no way, it also says how to get
   * closest, if asked.
   */
  std::optional<std::vector<Step>> find(World& world, Point from, Point target,
                                        const std::function<bool(Point)>& willDo, bool ladders = true,
                                        Closest* closest = nullptr);

  /**
   * The start of a way to a target by digging and placing, from what can be seen within so many tiles, last
   * move first. It goes to somewhere that will do, or part of the way to wherever in sight looks best. They
   * may not be able to walk back. Nothing if there's nowhere to go.
   */
  std::optional<std::vector<Step>> ahead(World& world, Point from, Point target, std::int32_t sight,
                                         const Means& means);

  /**
   * A whole way to somewhere that will do, last move first, through what's open already but for a few gaps,
   * which they place ladders or tiles to cross. It digs nothing. Nothing if there's no such way that's worth
   * taking.
   */
  std::optional<std::vector<Step>> mend(World& world, Point from, Point target, const Means& means);

private:
  /** Calls back with everywhere to get off when climbing the bare wall here, and how many ticks it takes.
   * That's onto the ground beside it, or a ladder further up. */
  static void scaleFrom(World& world, Point from, const std::function<void(Point, std::uint32_t)>& off);
  struct Seen {
    Point at;
    /** Where in `seen` it was come to from, and how. For ahead(), any fall after it is part of the same. */
    std::uint32_t before;
    How how;
  };
  /** Every tile come to so far, in order */
  std::vector<Seen> seen;
  /** Where each tile is in `seen`, plus one, or 0 for none, at the first free slot from where it hashes to */
  std::vector<std::uint32_t> slots;

  // For ahead() and mend(): how many ticks it takes to get to each place in `seen`, what they'd have left to
  // place by then, and which to look at next
  struct Spare {
    std::uint32_t tiles;
    std::uint32_t ladders;
  };
  struct Next {
    /** About how many ticks to the target, through here */
    std::uint32_t estimate;
    std::uint32_t place;
  };
  std::vector<std::uint32_t> costs;
  std::vector<Spare> spares;
  std::vector<Next> queue;

  static constexpr std::size_t most = 1 << 15; // tiles to look at
  // Each tile looked at adds two at most, and ahead() and mend() see far fewer, so this is never more than
  // half full
  static constexpr std::size_t slotCount = 4 * most;

  /** The slot that a tile has, or would get */
  [[nodiscard]] std::size_t slotOf(Point at) const;
  void visit(Point at, std::uint32_t before, How how);
  /** Takes note of a way to somewhere, if it's the quickest so far, with about how many ticks are left */
  void reach(Point at, How how, std::uint32_t before, std::uint32_t cost, Spare spare, std::uint32_t left);
  /** Takes the next place to look at out of the queue */
  Next closest();
  /** The way to a place in `seen`, last move first, with every tile of the falls in it */
  [[nodiscard]] std::vector<Step> wayTo(std::uint32_t place) const;
  /** Adds the step before the first of a way */
  static void addBefore(std::vector<Step>& path, Step step);
  /** Gets ready for the next search. It empties only the slots that were used, which for most are few. */
  void clear();
};

}
