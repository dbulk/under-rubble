#pragma once

#include "recipes.hpp"
#include "tiles.hpp"
#include "tools.hpp"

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

/** What's in one slot. It's what a tile is made of, or a thing. */
struct Stack {
  Tile what;
  std::uint32_t count;
  void fields(this auto& self, auto& visit) { visit(self.what, self.count); }
};

/** What a person carries: stacks of tiles and things, and the pickaxe they dig with, which takes up a slot of
 * its own. Only slots in use take any room. */
class Inventory {
public:
  explicit Inventory(std::uint32_t most) : slots(most) {}

  [[nodiscard]] std::uint32_t size() const { return slots; }
  [[nodiscard]] std::span<const Stack> stacks() const { return used; }
  [[nodiscard]] std::uint32_t emptySlots() const;
  /** How many things there are in all, but for the pickaxe */
  [[nodiscard]] std::uint32_t total() const;
  [[nodiscard]] bool hasRoom(Tile what) const { return roomFor(what) > 0; }
  /** How many more of something there's room for */
  [[nodiscard]] std::uint32_t roomFor(Tile what) const;
  [[nodiscard]] bool has(Tile what) const;
  [[nodiscard]] std::uint32_t count(Tile what) const;

  /** Fills slots that have some already, then empty ones. Returns how many there was no room for. */
  std::uint32_t add(Tile what, std::uint32_t count);
  /** Takes some out, or as many as there are */
  void remove(Tile what, std::uint32_t count = 1);
  /** Takes everything out but the pickaxe */
  void clear() { used.clear(); }

  /** What they dig with, and how many more tiles of rock it will do */
  [[nodiscard]] Tool tool() const { return held; }
  [[nodiscard]] std::uint32_t uses() const { return left; }
  /** The best pickaxe there's enough here to make, with or without a workbench near, whether or not there's
   * a slot for it */
  [[nodiscard]] Tool best(bool bench) const;
  /** Makes that out of what's here. It needs a slot, which can be one that this empties. Without one, or with
   * a pickaxe already, nothing changes and it's false. */
  bool make(bool bench);
  /** Whether make() would */
  [[nodiscard]] bool canMake(bool bench) const { return Inventory(*this).make(bench); }
  /** Makes something to carry, out of what's here. Without enough, or with no room for all of it, nothing
   * changes and it's false. */
  bool make(const Recipe& recipe);
  /** Whether that would */
  [[nodiscard]] bool canMake(const Recipe& recipe) const { return Inventory(*this).make(recipe); }
  /** Digs a tile of rock with it. After the last one it breaks, and its slot is empty again. */
  void wear();

  void fields(this auto& self, auto& visit) { visit(self.slots, self.used, self.held, self.left); }

private:
  std::uint32_t slots;
  std::vector<Stack> used;
  Tool held = Tool::hands;
  std::uint32_t left = 0;
};

/** What the main chest holds, which has room for as much as anyone brings: how many of each kind of tile and
 * thing */
class Hoard {
public:
  [[nodiscard]] std::uint64_t count(Tile what) const { return counts.at(static_cast<std::size_t>(what)); }
  [[nodiscard]] std::uint64_t total() const;
  void add(Tile what, std::uint64_t count) { counts.at(static_cast<std::size_t>(what)) += count; }
  /** Takes some out, or as many as there are */
  void remove(Tile what, std::uint64_t count = 1);
  /** Moves up to so many from here to someone, as far as there are any and there's room */
  void giveTo(Inventory& to, Tile what, std::uint32_t most);
  /** Takes everything someone carries */
  void takeAll(Inventory& from);

  void fields(this auto& self, auto& visit) { visit(self.counts); }

private:
  std::array<std::uint64_t, kinds.size()> counts{};
};

}
