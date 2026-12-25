#pragma once

#include "tiles.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace core {

// First guesses, to be tuned. Each inventory keeps its own number of slots, so that something can add to one.
// A bag takes about a minute of digging to fill, and is enough tiles to build a way out of most holes.
inline constexpr std::uint32_t personSlots = 8;
inline constexpr std::uint32_t mostInSlot = 10;

/** What's in one slot. All there is to carry so far is what tiles are made of. */
struct Stack {
  Tile what;
  std::uint32_t count;
  void fields(this auto& self, auto& visit) { visit(self.what, self.count); }
};

/** What a person carries. Only slots in use take any room. */
class Inventory {
public:
  explicit Inventory(std::uint32_t most) : slots(most) {}

  [[nodiscard]] std::uint32_t size() const { return slots; }
  [[nodiscard]] std::span<const Stack> stacks() const { return used; }
  /** How many things there are in all */
  [[nodiscard]] std::uint32_t total() const;
  [[nodiscard]] bool hasRoom(Tile what) const;
  [[nodiscard]] bool has(Tile what) const;
  [[nodiscard]] std::uint32_t count(Tile what) const;

  /** Fills slots that have some already, then empty ones. Returns how many there was no room for. */
  std::uint32_t add(Tile what, std::uint32_t count);
  /** Takes some out, or as many as there are */
  void remove(Tile what, std::uint32_t count = 1);
  /** Takes everything out */
  void clear() { used.clear(); }

  void fields(this auto& self, auto& visit) { visit(self.slots, self.used); }

private:
  std::uint32_t slots;
  std::vector<Stack> used;
};

/** What the main chest holds, which has room for as much as anyone brings: how many of each kind of tile */
class Hoard {
public:
  [[nodiscard]] std::uint64_t count(Tile what) const { return counts.at(static_cast<std::size_t>(what)); }
  [[nodiscard]] std::uint64_t total() const;
  void add(Tile what, std::uint64_t count) { counts.at(static_cast<std::size_t>(what)) += count; }
  /** Moves up to so many from here to someone, as far as there are any and there's room */
  void giveTo(Inventory& to, Tile what, std::uint32_t most);
  /** Takes everything someone carries */
  void takeAll(Inventory& from);

  void fields(this auto& self, auto& visit) { visit(self.counts); }

private:
  std::array<std::uint64_t, kinds.size()> counts{};
};

}
