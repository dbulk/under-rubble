#pragma once

#include "tiles.hpp"

#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace core {

// First guesses, to be tuned. Each inventory keeps its own number of slots, so that something can add to one.
inline constexpr std::uint32_t personSlots = 16;
inline constexpr std::uint32_t chestSlots = 64;
inline constexpr std::uint32_t mostInSlot = 99;

/** What's in one slot. All there is to carry so far is what tiles are made of. */
struct Stack {
  Tile what;
  std::uint32_t count;
};

/** What a person carries or a chest holds. Only slots in use take any room. */
class Inventory {
public:
  explicit Inventory(std::uint32_t most) : slots(most) {}
  /** One that was saved, or that has more slots than it did */
  Inventory(std::uint32_t most, std::vector<Stack> held) : slots(most), used(std::move(held)) {}

  [[nodiscard]] std::uint32_t size() const { return slots; }
  [[nodiscard]] std::span<const Stack> stacks() const { return used; }
  /** How many things there are in all */
  [[nodiscard]] std::uint32_t total() const;
  [[nodiscard]] bool hasRoom(Tile what) const;
  [[nodiscard]] bool has(Tile what) const;

  /** Fills slots that have some already, then empty ones. Returns how many there was no room for. */
  std::uint32_t add(Tile what, std::uint32_t count);
  /** Takes one out, if there is one */
  void remove(Tile what);
  /** Moves everything there's room for, and keeps the rest */
  void moveTo(Inventory& other);

private:
  std::uint32_t slots;
  std::vector<Stack> used;
};

}
