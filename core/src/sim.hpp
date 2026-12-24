#pragma once

#include "items.hpp"
#include "paths.hpp"
#include "presence.hpp"
#include "world.hpp"

#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace core {

inline constexpr int ticksPerSecond = 20;

/** Goes in saves. Raise it whenever what's in one changes, which is all in save.cpp. */
inline constexpr std::uint32_t saveVersion = 4;

/** Something in a person's queue to do. They don't know who put it there. */
struct Job {
  /** Unload puts everything they carry in the chest there, as far as it fits */
  enum class Kind : std::uint8_t { walk, dig, unload };
  Kind kind;
  Point at;
};

/** What someone outside asks for, which is all that a replay needs besides the seed */
struct Order {
  /** Stop drops every job, and any digging that's half done. Join brings in someone new, who gets the next
   * number, whoever the order names. Chest puts an empty one there, and is nobody's in particular. */
  enum class Kind : std::uint8_t { walk, dig, stop, join, chest, unload };
  /** The tick it happens on */
  std::uint64_t tick;
  std::uint32_t person;
  Kind kind;
  Point at;
};

inline constexpr std::int32_t usualSight = 12; // a first guess

struct Person {
  enum class Doing : std::uint8_t { nothing, moving, digging };
  /** The tile they're in, or are moving out of */
  Point at;
  Doing doing = Doing::nothing;
  /** The tile being moved into or dug */
  Point to;
  /** The ticks that takes, from the first to the last. Nothing about them changes in between. */
  std::uint64_t start = 0;
  std::uint64_t end = 0;
  std::deque<Job> jobs;
  /** The rest of the way to the first job, or the start of it when that's to dig, last move first */
  std::vector<Point> path;
  /** The fewest steps there have been left to what they're digging towards, and how many times they've looked
   * since without getting closer, as they give up after a few */
  std::uint32_t closest = UINT32_MAX;
  std::uint32_t tries = 0;
  /** How many tiles away they can see when they dig, each way. Seeing further makes for better ways. */
  std::int32_t sight = usualSight;
  /** What they dug and still have. With no room for a tile, they don't dig it. */
  Inventory carried{personSlots};
};

using Chests = std::map<Point, Inventory, RowByRow>;

/** The whole simulation. What it does depends only on the seed, the orders and the ticks. */
class Sim {
public:
  /** Starts with one person, on the ground in the middle */
  explicit Sim(std::uint64_t seed);

  void tick();
  /** How many ticks there have been */
  [[nodiscard]] std::uint64_t now() const { return ticks; }

  /**
   * Takes an order for a tick still to come, or refuses one for a tick that has been. Those for the same tick
   * happen as they came. One that can't be done when its tick comes does nothing.
   */
  bool order(const Order& order);

  /** By number, from 1, which nobody else is ever given. Null if there's nobody with it. */
  [[nodiscard]] const Person* person(std::uint32_t number) const;

  /** By where they are */
  [[nodiscard]] const Chests& allChests() const { return chests; }

  /** Who and what is in a chunk */
  [[nodiscard]] const Presence::Here& in(Place place) const { return presence.in(place); }

  /** Everything the next tick depends on, as one number */
  [[nodiscard]] std::uint64_t hash() const;

  /** Everything needed to carry on later, in either build, exactly as if it had never stopped */
  [[nodiscard]] std::vector<std::uint8_t> save() const;
  /** Nothing if the save is damaged, or from another version of saves or of the generator */
  static std::optional<Sim> load(std::span<const std::uint8_t> bytes);

  /** To look at. Only orders may change it. */
  [[nodiscard]] World& land() { return world; }
  [[nodiscard]] const World& land() const { return world; }

private:
  World world;
  std::uint64_t ticks = 0;
  std::vector<Person> people;
  Chests chests;
  Presence presence;
  Search search;
  std::multimap<std::uint64_t, Order> orders; // which keeps those for one tick as they came

  void obey(const Order& order);
  void finish(Person& person, std::uint32_t number);
  void choose(Person& person);
  /** The way to someone's first job, or nothing if they give up on it */
  std::optional<std::vector<Point>> look(Person& person);
  void begin(Person& person, Person::Doing doing, Point to, std::uint32_t lasting) const;
};

}
