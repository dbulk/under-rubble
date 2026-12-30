#pragma once

#include "paths.hpp"
#include "tiles.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace core {

/** How big a rectangle of tiles is */
struct Size {
  std::int32_t wide = 0;
  std::int32_t tall = 0;
  bool operator==(const Size&) const = default;
  void fields(this auto& self, auto& visit) { visit(self.wide, self.tall); }
};
inline constexpr std::int32_t longestSide = 64; // tiles, of what one order can have cleared or built

/** What someone does when they've seen to their needs and were told nothing else. roles.hpp has what each
 * cares about. Saves hold these: add to the end. */
enum class Role : std::uint8_t { none, builder, miner, farmer };
/** What it's called. ROLES in src/core.ts has to say the same, in the same order, which test/wasm.test.ts
 * checks. */
constexpr std::string_view nameOf(Role role) {
  switch (role) {
  case Role::none: return "none";
  case Role::builder: return "builder";
  case Role::miner: return "miner";
  case Role::farmer: return "farmer";
  }
  return {};
}
constexpr Role lastOf(Role) { return Role::farmer; }

/** What someone outside asks for, which is all that a replay needs besides the seed */
struct Order {
  /** Stop drops every job, and any digging that's half done. Join brings in someone new, who gets the next
   * number. Unload has them take what they carry to the main chest, full or not. Place builds with something
   * they carry. Clear digs everything in a rectangle, which can be a shaft, a tunnel or a room. Give puts a
   * slotful of something in their bag, or as much as there's room for, from nowhere, to try things with.
   * Make has them follow the recipe for something once, from what they carry by the time they get to it.
   * Wall puts a tile they carry behind another, where there's open sky. Fetch takes a slotful of something
   * out of the main chest. Build is a goal: a room of this size inside, with a floor, walls, a roof, a wall
   * behind and a door, made of whatever is there and the material for the rest, which they get for
   * themselves. Home is a goal made of that one: the same room, with a bed and a torch in it. Gather has
   * them find a slotful of what's in the ground, or of wood, and bring it to the main chest. House is two
   * goals, a floor each within this size, a room under a home, with a hatch and a ladder between. Pick has
   * them pick up everything that lies loose in a tile. Role sets what they do by themselves from then on,
   * until it's set again, and leaves their jobs as they are. Field is a goal too: a row of grain as wide as
   * the size, along the bottom of it, to plant and harvest. Saves hold these: add to the end, and to
   * orderKinds below, which is all that the lab and saves need. */
  enum class Kind : std::uint8_t {
    walk,
    dig,
    stop,
    join,
    unload,
    place,
    clear,
    give,
    make,
    wall,
    fetch,
    build,
    home,
    gather,
    house,
    pick,
    role,
    field
  };
  /** The tick it happens on */
  std::uint64_t tick;
  std::uint32_t person;
  Kind kind;
  /** With a size, the top left of it */
  Point at;
  /** Air for none */
  Tile material = Tile::air;
  Size size{};
  Role role = Role::none;

  void fields(this auto& self, auto& visit) {
    visit(self.tick, self.person, self.kind, self.at, self.material, self.size, self.role);
  }
};

/** What a kind of order is called, and which parts of an order it uses. The rest make no difference to it. */
struct OrderKind {
  Order::Kind kind;
  std::string_view name;
  bool person;
  bool tile;
  bool material;
  bool size;
  bool role = false;
};

/** Every kind of order, in the order of their numbers. ORDERS in src/core.ts has to say the same, which
 * test/wasm.test.ts checks. */
inline constexpr auto orderKinds = std::to_array<OrderKind>({
    {.kind = Order::Kind::walk,
     .name = "walk",
     .person = true,
     .tile = true,
     .material = false,
     .size = false},
    {.kind = Order::Kind::dig, .name = "dig", .person = true, .tile = true, .material = false, .size = false},
    {.kind = Order::Kind::stop,
     .name = "stop",
     .person = true,
     .tile = false,
     .material = false,
     .size = false},
    {.kind = Order::Kind::join,
     .name = "join",
     .person = false,
     .tile = true,
     .material = false,
     .size = false},
    {.kind = Order::Kind::unload,
     .name = "unload",
     .person = true,
     .tile = false,
     .material = false,
     .size = false},
    {.kind = Order::Kind::place,
     .name = "place",
     .person = true,
     .tile = true,
     .material = true,
     .size = false},
    {.kind = Order::Kind::clear,
     .name = "clear",
     .person = true,
     .tile = true,
     .material = false,
     .size = true},
    {.kind = Order::Kind::give,
     .name = "give",
     .person = true,
     .tile = false,
     .material = true,
     .size = false},
    {.kind = Order::Kind::make,
     .name = "make",
     .person = true,
     .tile = false,
     .material = true,
     .size = false},
    {.kind = Order::Kind::wall,
     .name = "wall",
     .person = true,
     .tile = true,
     .material = true,
     .size = false},
    {.kind = Order::Kind::fetch,
     .name = "fetch",
     .person = true,
     .tile = false,
     .material = true,
     .size = false},
    {.kind = Order::Kind::build,
     .name = "build",
     .person = true,
     .tile = true,
     .material = true,
     .size = true},
    {.kind = Order::Kind::home, .name = "home", .person = true, .tile = true, .material = true, .size = true},
    {.kind = Order::Kind::gather,
     .name = "gather",
     .person = true,
     .tile = false,
     .material = true,
     .size = false},
    {.kind = Order::Kind::house,
     .name = "house",
     .person = true,
     .tile = true,
     .material = true,
     .size = true},
    {.kind = Order::Kind::pick,
     .name = "pick",
     .person = true,
     .tile = true,
     .material = false,
     .size = false},
    {.kind = Order::Kind::role,
     .name = "role",
     .person = true,
     .tile = false,
     .material = false,
     .size = false,
     .role = true},
    {.kind = Order::Kind::field,
     .name = "field",
     .person = true,
     .tile = true,
     .material = false,
     .size = true},
});
static_assert(std::ranges::all_of(orderKinds, [](const OrderKind& each) {
  return &each - orderKinds.data() == static_cast<std::ptrdiff_t>(each.kind);
}));
constexpr Order::Kind lastOf(Order::Kind) { return orderKinds.back().kind; }

/** Why an order can't be done, as far as can be told before anyone tries. Late is for a tick that has been,
 * unknown is no kind of order there is, person is for nobody there is, and material is one that's no use for
 * it. Small is with no room for what goes in it, large is over longestSide, and far is outside the world.
 * Solid is for someone to join inside the ground, chest is to build over the main chest or dig out what it
 * stands on, and role is one there isn't. */
enum class Refusal : std::uint8_t {
  none,
  late,
  unknown,
  person,
  material,
  small,
  large,
  far,
  solid,
  chest,
  role
};
/** What it's called. REFUSALS in src/core.ts has to say the same, in the same order, which test/wasm.test.ts
 * checks. */
constexpr std::string_view nameOf(Refusal why) {
  switch (why) {
  case Refusal::none: return "none";
  case Refusal::late: return "late";
  case Refusal::unknown: return "unknown";
  case Refusal::person: return "person";
  case Refusal::material: return "material";
  case Refusal::small: return "small";
  case Refusal::large: return "large";
  case Refusal::far: return "far";
  case Refusal::solid: return "solid";
  case Refusal::chest: return "chest";
  case Refusal::role: return "role";
  }
  return {};
}

}
