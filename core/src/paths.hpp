#pragma once

#include "world.hpp"

#include <cstdint>
#include <functional>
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

/** Every single move there is from a tile: along, or up or down a step. With nothing underfoot, the only way
 * is down. */
std::vector<Point> moves(World& world, Point from);

/** Whether someone standing here can dig a tile, which is one next to them, and not around a closed corner */
bool reaches(World& world, Point from, Point target);

/**
 * The shortest way to the nearest tile that will do, last move first, so that taking one is a pop_back. It's
 * empty when already there, and nothing when there's no way. It looks no further than a little way around the
 * start and the target, and at a limited number of tiles, so the same search always gives up at the same
 * point.
 */
std::optional<std::vector<Point>> findPath(World& world, Point from, Point target,
                                           const std::function<bool(Point)>& willDo);

}
