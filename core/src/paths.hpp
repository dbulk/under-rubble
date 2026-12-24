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

  /** The slot that a tile has, or would get */
  [[nodiscard]] std::size_t slotOf(Point at) const;
  void visit(Point at, std::uint32_t before);
  /** Empties only the slots that were used, which for most searches are few */
  void clear();
};

}
