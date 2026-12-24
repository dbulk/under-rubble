#pragma once

#include "items.hpp"
#include "orders.hpp"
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
inline constexpr std::uint32_t saveVersion = 7;

/** Something in a person's queue to do. They don't know who put it there. */
struct Job {
  /** To walk or unload where there's no open way, they dig and build one, but nobody walks into solid
   * ground. Unload puts everything they carry in the chest there, as far as it fits. Place
   * needs one of the material on them, and something solid beside the tile for it to hold on to. */
  enum class Kind : std::uint8_t { walk, dig, unload, place };
  Kind kind;
  Point at;
  /** What to place, or air for the other kinds */
  Tile material = Tile::air;
};

inline constexpr std::int32_t usualSight = 12; // a first guess

struct Person {
  enum class Doing : std::uint8_t { nothing, moving, digging, placing };
  /** The tile they're in, or are moving out of */
  Point at;
  Doing doing = Doing::nothing;
  /** The tile being moved into, dug or placed */
  Point to;
  /** The ticks that takes, from the first to the last. Nothing about them changes in between. */
  std::uint64_t start = 0;
  std::uint64_t end = 0;
  std::deque<Job> jobs;
  /** The rest of the way to the first job, or the start of it when they're making it, last move first */
  std::vector<Point> path;
  /** Whether that way is one to dig and build as they go, and not one that was open */
  bool making = false;
  /** The fewest steps there have been left to what they're making a way towards, and how many times they've
   * looked since without getting closer, as they give up after a few. When placing, tries is how many ticks
   * they've waited for someone to get out of the way. */
  std::uint32_t closest = UINT32_MAX;
  std::uint32_t tries = 0;
  /** How many tiles away they can see when they make a way, each way. Seeing further makes for better ways.
   */
  std::int32_t sight = usualSight;
  /** What they dug and still have, which is also what they can place. With no room for a tile, they don't dig
   * it. */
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
   * Takes an order for a tick still to come, or refuses one for a tick that has been, of no known kind, or
   * without the material it needs.
   * Those for the same tick happen as they came. One that can't be done when its tick comes does nothing.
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
  void choose(Person& person, std::uint32_t number);
  /** Whether a job to place something could be done now, by someone in the right spot */
  bool canPlace(const Person& person, const Job& job);
  /** Whether a tile could be placed somewhere empty, with no chest or tree in it */
  bool fills(Point at);
  /** Whether someone making a way could place a tile here, either where they stand, to end up on top of it,
   * or as the floor of their next step */
  bool canBuild(const Person& person, std::uint32_t number, Point at);
  /** Where someone making a way needs a tile before their next step, if they do */
  std::optional<Point> missing(const Person& person);
  /** Whether anyone else is in a tile, or on their way into it */
  [[nodiscard]] bool taken(Point at, std::uint32_t besides) const;
  /** The way to someone's first job, or nothing if they give up on it */
  std::optional<std::vector<Point>> look(Person& person, std::uint32_t number);
  void begin(Person& person, Person::Doing doing, Point to, std::uint32_t lasting) const;
};

}
