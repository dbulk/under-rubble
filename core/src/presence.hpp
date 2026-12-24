#pragma once

#include "paths.hpp"
#include "world.hpp"

#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace core {

/** Row by row, so that chests are always gone through in the same order */
struct RowByRow {
  bool operator()(Point a, Point b) const { return a.y != b.y ? a.y < b.y : a.x < b.x; }
};

/**
 * Who and what is in each chunk, so that nobody has to go through everyone to find them. It can all be worked
 * out again from where they are, so it isn't hashed or saved. The lists are in order, and so never show who
 * came first, which a save wouldn't know.
 */
class Presence {
public:
  struct Here {
    /** The numbers of those whose tile is here, even if they're moving out of it */
    std::vector<std::uint32_t> people;
    std::vector<Point> chests;
  };

  /** It's only good until something changes */
  [[nodiscard]] const Here& in(Place place) const {
    static const Here nothing;
    const auto found = places.find(place);
    return found != places.end() ? found->second : nothing;
  }

  void enter(std::uint32_t number, Point at) {
    auto& people = places[World::placeOf(at.x, at.y)].people;
    people.insert(std::ranges::lower_bound(people, number), number);
  }

  void move(std::uint32_t number, Point from, Point to) {
    const auto before = World::placeOf(from.x, from.y);
    if (before == World::placeOf(to.x, to.y)) return;
    const auto found = places.find(before);
    auto& people = found->second.people;
    people.erase(std::ranges::lower_bound(people, number));
    if (people.empty() && found->second.chests.empty()) places.erase(found);
    enter(number, to);
  }

  /** For a chest that wasn't there before */
  void put(Point chest) {
    auto& chests = places[World::placeOf(chest.x, chest.y)].chests;
    chests.insert(std::ranges::lower_bound(chests, chest, RowByRow{}), chest);
  }

private:
  std::unordered_map<Place, Here, World::Spread> places;
};

}
