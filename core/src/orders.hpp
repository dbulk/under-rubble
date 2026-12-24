#pragma once

#include "paths.hpp"
#include "tiles.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace core {

/** What someone outside asks for, which is all that a replay needs besides the seed */
struct Order {
  /** Stop drops every job, and any digging that's half done. Join brings in someone new, who gets the next
   * number. Chest puts an empty one there, and is nobody's in particular. Place builds with something they
   * carry. Saves hold these: add to the end, and to orderKinds below, which is all that the lab and saves
   * need. */
  enum class Kind : std::uint8_t { walk, dig, stop, join, chest, unload, place };
  /** The tick it happens on */
  std::uint64_t tick;
  std::uint32_t person;
  Kind kind;
  Point at;
  /** Air for none */
  Tile material = Tile::air;
};

/** What a kind of order is called, and which parts of an order it uses. The rest make no difference to it. */
struct OrderKind {
  Order::Kind kind;
  std::string_view name;
  bool person;
  bool tile;
  bool material;
};

/** Every kind of order, in the order of their numbers. ORDERS in src/core.ts has to say the same, which
 * test/wasm.test.ts checks. */
inline constexpr auto orderKinds = std::to_array<OrderKind>({
    {.kind = Order::Kind::walk, .name = "walk", .person = true, .tile = true, .material = false},
    {.kind = Order::Kind::dig, .name = "dig", .person = true, .tile = true, .material = false},
    {.kind = Order::Kind::stop, .name = "stop", .person = true, .tile = false, .material = false},
    {.kind = Order::Kind::join, .name = "join", .person = false, .tile = true, .material = false},
    {.kind = Order::Kind::chest, .name = "chest", .person = false, .tile = true, .material = false},
    {.kind = Order::Kind::unload, .name = "unload", .person = true, .tile = true, .material = false},
    {.kind = Order::Kind::place, .name = "place", .person = true, .tile = true, .material = true},
});
static_assert(std::ranges::all_of(orderKinds, [](const OrderKind& each) {
  return &each - orderKinds.data() == static_cast<std::ptrdiff_t>(each.kind);
}));

}
