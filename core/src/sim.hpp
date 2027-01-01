#pragma once

#include "items.hpp"
#include "needs.hpp"
#include "orders.hpp"
#include "paths.hpp"
#include "presence.hpp"
#include "tools.hpp"
#include "world.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace core {

inline constexpr int ticksPerSecond = 20;

/** Goes in saves. Raise it whenever what's in one changes, which is any fields() or save.cpp. */
inline constexpr std::uint32_t saveVersion = 41;

/** The last of an enum whose numbers all have a nameOf(). The compiler says so if one doesn't. */
template <typename Named> constexpr Named lastNamed() {
  std::uint8_t last = 0;
  while (!nameOf(static_cast<Named>(last + 1)).empty()) ++last;
  return static_cast<Named>(last);
}

/** Where a part of what people build meets another, or the land: a door in a side, by its bottom left, or a
 * hatch in the floor or the roof. For a mine it's only a gap, with air.
 * It belongs to the parts on both sides, and each lists it. */
struct Opening {
  Tile what = Tile::door;
  Point at{};

  void fields(this auto& self, auto& visit) { visit(self.what, self.at); }
  bool operator==(const Opening&) const = default;
};

/** Something in a person's queue to do. They don't know who put it there. */
struct Job {
  /** To walk or unload where there's no open way, they dig and build one, but nobody walks into solid
   * ground. Unload puts everything they carry in the main chest, which is where it's at. Place
   * needs one of the material on them, and something solid beside the tile for it to hold on to. Digging
   * where there's a thing takes that down. Clear
   * digs a rectangle a tile at a time, but for any ladders and things, and at is the one they're on. Where
   * there's nothing under the last row they place a floor, from what they carry. Gather with no material cuts
   * trees until they have enough wood, going on to the next nearest, and is only ever a need. With one, it
   * finds some, digs until they have what's left to bring, and takes it to the chest. Until they see any, at
   * is where they're headed to look. As a step it's for themselves, and they keep a slotful. Craft puts down
   * a workbench, making one first if they have to, makes a pickaxe at it and picks it up again. That's only
   * ever a need too, and at is where the bench goes. Make follows a recipe once, wherever they are, and at is
   * only where they were to be by then. Wall places the wall behind a tile, and fetch takes a slotful out of
   * the main chest, which is where it's at. As a step, for something that takes a pickaxe to get, it waits
   * there until someone brings some. Build, home, hall, shaft, tunnel and steps are goals, as in
   * goals.hpp: they're never done as they are, but by the steps they put in front of them. Pick is to pick up
   * what lies loose in a tile, of a material or of anything, as far as there's room for it. Sleep and eat are
   * only ever for a need of their own, as in needs.hpp, at a place they've chosen for it. Field is one more
   * goal. */
  enum class Kind : std::uint8_t {
    walk,
    dig,
    unload,
    place,
    clear,
    gather,
    craft,
    make,
    wall,
    fetch,
    build,
    home,
    hall,
    shaft,
    tunnel,
    steps,
    sleep,
    eat,
    pick,
    field,
    level
  };
  Kind kind;
  Point at;
  /** What to place, make, fetch, gather, pick up or build with, or air for none */
  Tile material = Tile::air;
  /** What it's for. Work is what they were told to do. A need is something they thought of themselves, which
   * has to be done before the job behind it can be, such as unloading when their bag is full. Back is the
   * walk from there to where they put that job off. See putOff(). A step is towards the goal right behind it,
   * and which one comes next is worked out only once it's done, or can't be. It can be a goal too. */
  enum class Part : std::uint8_t { work, need, back, step };
  Part part = Part::work;
  /** What to clear, or the inside of the part to build, from its top left. To clear, they take it a row at a
   * time from the top, there and back, so that they always have a floor and never have to climb, and
   * fromRight is which side they started from. */
  Point corner{};
  Size size{};
  bool fromRight = false;
  /** For a goal, the ways into the part and out of it, at least one. Under a hatch in the roof there's a
   * ladder that stays. */
  std::vector<Opening> openings{};
  /** Whether they're going over it again, for holes in the floor that they had nothing to fill with the first
   * time. They only do so once, so that it always ends. */
  bool again = false;
  /** To gather a material, how many are still to be brought to the chest, and how many trips there have
   * brought none. To fetch, the most to take, if that's less than a slotful, and the same to pick up.
   * For a goal, the least there has been left to do, and how many steps they've taken since without getting
   * further, as they give up after a while. With 0 left they're done with it, or have given up, and are only
   * tidying up. */
  std::uint32_t left = UINT32_MAX;
  std::uint32_t tries = 0;
  /** To meet a need, which of its ways this is */
  std::uint8_t way = 0;
  /** For a field, whether they've harvested any of it, to take to the chest once they're done */
  bool reaped = false;

  void fields(this auto& self, auto& visit) {
    visit(self.kind, self.at, self.material, self.part);
    if (self.kind == Kind::clear) visit(self.corner, self.size, self.fromRight, self.again);
    if (self.finds() || self.kind == Kind::fetch) visit(self.left, self.tries);
    if (self.kind == Kind::pick) visit(self.left);
    if (self.isGoal()) visit(self.corner, self.size, self.openings, self.left, self.tries);
    if (needFor(self.kind)) visit(self.way);
    if (self.isField()) visit(self.reaped);
  }

  [[nodiscard]] bool isGoal() const {
    return kind == Kind::build || kind == Kind::home || kind == Kind::hall || isWay() || isField() ||
           isSite();
  }
  /** Whether it's a row of plants, with no walls and no openings. What it's in counts as part of it. */
  [[nodiscard]] bool isField() const { return kind == Kind::field; }
  /** Whether it's ground to level for a tower, which claims it until the ground floor takes its place */
  [[nodiscard]] bool isSite() const { return kind == Kind::level; }
  /** Whether it's part of a mine. Those have no walls, and one opening: the tile that they lead on from. */
  [[nodiscard]] bool isWay() const {
    return kind == Kind::shaft || kind == Kind::tunnel || kind == Kind::steps;
  }
  /** Whether it's somewhere to be, with walls around it, and not a field, part of a mine or ground to level
   */
  [[nodiscard]] bool isRoom() const { return isGoal() && !isWay() && !isField() && !isSite(); }
  /** For steps and tunnels, the row that someone in a column of it stands in */
  [[nodiscard]] std::int32_t footIn(std::int32_t x) const;
  /** Whether it's the same goal as another, whoever is on it and however far they've got */
  [[nodiscard]] bool isSame(const Job& other) const {
    return isGoal() && kind == other.kind && corner == other.corner && size == other.size;
  }
  /** Whether two goals can't both be so, as one's walls are in the other's way, or shut an opening of it */
  [[nodiscard]] bool clashes(const Job& other) const;
  /** Whether it's a goal that they were told of or took on, and not one that's done or given up on */
  [[nodiscard]] bool isUnderway() const { return isGoal() && part == Part::work && left != 0; }
  [[nodiscard]] bool digs() const { return kind == Kind::dig || kind == Kind::clear || kind == Kind::gather; }
  /** Whether it's to meet a need that can't be met just anywhere, such as hunger, so that they have to get
   * there */
  [[nodiscard]] bool cannotWait() const;
  /** Whether it's to gather a material for the chest, and not wood for themselves */
  [[nodiscard]] bool finds() const { return kind == Kind::gather && material != Tile::air; }
  /** Whether it's to plant a tree, and not just in place of one they've cut on the way to something else */
  [[nodiscard]] bool plantsTree() const {
    return kind == Kind::place && material == Tile::fruit && part == Part::work;
  }
  /** Whether a tile is in what they're to clear */
  [[nodiscard]] bool clears(Point tile) const;
  /** Whether it needs something on them to put somewhere */
  [[nodiscard]] bool places() const { return kind == Kind::place || kind == Kind::wall; }
  /** Whether a tile is where a door goes in what they're to build, and the same for a hatch */
  [[nodiscard]] bool doorway(Point tile) const;
  [[nodiscard]] bool hatchway(Point tile) const;
  /** Whether a tile is in what they're to build, walls and all, or only in its floor, walls or roof */
  [[nodiscard]] bool covers(Point tile) const;
  [[nodiscard]] bool keeps(Point tile) const;
  /** Whether a tile is in the floor of what they're to clear, in the part they're done with */
  [[nodiscard]] bool floored(Point tile) const;
  /** Whether a tile is in the part of it that they've been over */
  [[nodiscard]] bool cleared(Point tile) const { return clears(tile) && tile.y <= at.y; }
  /** Leaves only tidying up to do, for a goal */
  void finish() { left = tries = 0; }
  /** Goes back to the first tile to clear. What's still clear takes no time to go over again. */
  void restart() { at = {fromRight ? corner.x + size.wide - 1 : corner.x, corner.y}; }
  /** Goes on to the next tile to clear, if there is one */
  bool advance();

private:
  /** Which way they're going along the row they're on */
  [[nodiscard]] bool rightwards() const { return ((at.y - corner.y) % 2 == 0) != fromRight; }
};
/** What a kind of job is called. JOBS in src/core.ts has to say the same, in the same order, which
 * test/wasm.test.ts checks. */
constexpr std::string_view nameOf(Job::Kind kind) {
  switch (kind) {
  case Job::Kind::walk: return "walk";
  case Job::Kind::dig: return "dig";
  case Job::Kind::unload: return "unload";
  case Job::Kind::place: return "place";
  case Job::Kind::clear: return "clear";
  case Job::Kind::gather: return "gather";
  case Job::Kind::craft: return "craft";
  case Job::Kind::make: return "make";
  case Job::Kind::wall: return "wall";
  case Job::Kind::fetch: return "fetch";
  case Job::Kind::build: return "build";
  case Job::Kind::home: return "home";
  case Job::Kind::hall: return "hall";
  case Job::Kind::shaft: return "shaft";
  case Job::Kind::tunnel: return "tunnel";
  case Job::Kind::steps: return "steps";
  case Job::Kind::sleep: return "sleep";
  case Job::Kind::eat: return "eat";
  case Job::Kind::pick: return "pick";
  case Job::Kind::field: return "field";
  case Job::Kind::level: return "level";
  }
  return {};
}
constexpr Job::Kind lastOf(Job::Kind) { return lastNamed<Job::Kind>(); }
constexpr Job::Part lastOf(Job::Part) { return Job::Part::step; }

/** The kind of job that meets a need, and the need that a kind of job is for, if it's for one */
constexpr Job::Kind actionFor(Need need) {
  switch (need) {
  case Need::tiredness: return Job::Kind::sleep;
  case Need::hunger: return Job::Kind::eat;
  }
  return {};
}
constexpr std::optional<Need> needFor(Job::Kind kind) {
  for (std::size_t i = 0; i < needs.size(); ++i) {
    if (actionFor(static_cast<Need>(i)) == kind) return static_cast<Need>(i);
  }
  return std::nullopt;
}
inline bool Job::cannotWait() const {
  const auto need = needFor(kind);
  return need && !core::kind(*need).anywhere();
}

/** Puts off the first job, for someone here to see to a need before it, and then come back. A need can be put
 * off for another in the same way, to any depth. If they were only on their way back, they come back to here
 * instead. */
void putOff(std::deque<Job>& jobs, Job need, Point here);
/** Gives up on the first job, which is a need, and on what it was for, or they'd only put that off again. If
 * that was a need too, what it was for goes as well. */
void giveUpNeed(std::deque<Job>& jobs);
/** Gives up on the first job, which is a goal, and on any that it was a step towards. That leaves only
 * tidying up after the outermost. */
void giveUpGoal(std::deque<Job>& jobs);
/** Whether every need has a way back and then a job behind it, as the two above count on, and every step a
 * goal */
[[nodiscard]] bool inOrder(const std::deque<Job>& jobs);

/** A fruit or grain in the ground, or the part of a tree where fruit grows. Nothing happens to it until its
 * tick. */
struct Plant {
  /** When it becomes a tree or ripe grain, or tries to, or when the fruit is ripe, or falls */
  std::uint64_t tick = 0;
  Point at{};
  /** The number of whoever planted it, whose tree it is too, or of whoever took what fell before */
  std::uint32_t planter = 0;

  void fields(this auto& self, auto& visit) { visit(self.tick, self.at, self.planter); }
};

inline constexpr std::int32_t usualSight = 12; // a first guess
inline constexpr std::uint32_t usualJudgment = 100;

/** A goal that someone gave up on */
struct GaveUp {
  /** When, or 0 if they never have */
  std::uint64_t tick = 0;
  Job::Kind goal = Job::Kind::build;
  /** Its top left */
  Point at{};
  /** What they couldn't get for it, or air if they had it all, and still got no further */
  Tile lacks = Tile::air;

  void fields(this auto& self, auto& visit) { visit(self.tick, self.goal, self.at, self.lacks); }
};

struct Person {
  /** Dead is for good, from start on. They keep their number, and are nowhere in the world. */
  enum class Doing : std::uint8_t { nothing, moving, digging, placing, crafting, sleeping, eating, dead };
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
  std::vector<Step> path;
  /** Whether that way is one to dig and build as they go, and not one that was open */
  bool making = false;
  /** The fewest steps there have been left to what they're making a way towards, and how many times they've
   * looked since without getting closer, as they give up after a few */
  std::uint32_t closest = UINT32_MAX;
  std::uint32_t tries = 0;
  /** How many ticks they've waited for someone to get out of the way of a tile they're to place. They give up
   * on that after a while too. */
  std::uint32_t waited = 0;
  /** How many tiles away they can see when they make a way, each way. Seeing further makes for better ways.
   */
  std::int32_t sight = usualSight;
  /** How well they judge which way to dig, in percent of how much the walking still to come counts. A novice
   * would have less, and dig whatever is the least work now. Everyone has the same for now. */
  std::uint32_t judgment = usualJudgment;
  /** What they dug and still have, which is also what they can place. When they come to a tile they've no
   * room for, they go and unload first. On the way there they dig it anyway, and it's lost. Their pickaxe is
   * in here too. When it breaks they make the best they can from what they carry, or go up for wood. */
  Inventory carried{personSlots};
  /** The tick from which they can go for wood again, as there may have been none to find */
  std::uint64_t nextWood = 0;
  /** The last goal they gave up on, to say why */
  GaveUp gaveUp;
  /** How tired they are, and so on */
  Levels levels;
  /** What they do by themselves */
  Role role = Role::none;
  /** What they put down only to get somewhere, the last of it last, to take back once they've nothing else to
   * do. See tidyWay(). */
  std::vector<Point> litter;
  /** Whether they're on their way to take some back, for which they never dig or build */
  bool tidying = false;
  /** Whether they were last told to walk somewhere, or to stop, and so stay there, on whatever they put down
   * for it */
  bool posted = false;

  [[nodiscard]] bool alive() const { return doing != Doing::dead; }

  void fields(this auto& self, auto& visit) {
    visit(self.at, self.doing);
    // What's left over from before makes no difference
    if (self.doing != Doing::nothing) visit(self.to, self.start, self.end);
    visit(self.jobs, self.path, self.making, self.closest, self.tries, self.waited, self.sight, self.judgment,
          self.carried, self.nextWood, self.gaveUp, self.levels, self.role, self.litter, self.tidying,
          self.posted);
  }
};
/** Forgets someone's way, and how it was going */
void startOver(Person& person);
/** Whether someone here is in the right spot to place a tile. They can do it where they stand, and end up on
 * top of it, which is the way to fill a deep hole, or to get out of one. */
bool placesFrom(World& world, Point from, Point target, Tile what);
/** What they carry that can be stood on and that they'd miss least, which is whatever is quickest to dig, and
 * what someone made only when there's nothing else. Air if they have none. */
Tile leastMissed(const Person& person);
/** The same as for jobs, for what someone is doing, and DOING in src/core.ts */
constexpr std::string_view nameOf(Person::Doing doing) {
  switch (doing) {
  case Person::Doing::nothing: return "nothing";
  case Person::Doing::moving: return "moving";
  case Person::Doing::digging: return "digging";
  case Person::Doing::placing: return "placing";
  case Person::Doing::crafting: return "crafting";
  case Person::Doing::sleeping: return "sleeping";
  case Person::Doing::eating: return "eating";
  case Person::Doing::dead: return "dead";
  }
  return {};
}
constexpr Person::Doing lastOf(Person::Doing) { return lastNamed<Person::Doing>(); }
/** What someone is doing while they meet a need */
constexpr Person::Doing doingFor(Need need) {
  switch (need) {
  case Need::tiredness: return Person::Doing::sleeping;
  case Need::hunger: return Person::Doing::eating;
  }
  return {};
}

/** Somewhere closed in: solid tiles, doors or hatches all around, a wall behind all of it, and a door or a
 * hatch to get in by.
 * Nothing keeps these. They're worked out from the land when asked for. */
struct Room {
  std::vector<Point> tiles;
  std::uint32_t doors = 0;
  std::uint32_t hatches = 0;
  std::uint32_t beds = 0;
  std::uint32_t torches = 0;
};

/** A goal that belongs to the society, and not to whoever is on it, from when anyone first takes it on. It's
 * done once its left is 0. Each is one part, which is whole or broken by itself, and those that share an
 * opening are joined there. */
struct Shared {
  Job goal{};
  /** Whether it was done, and something it needs isn't so any more. Without a door of its own it isn't done
   * at all. */
  bool broken = false;
  /** The tick from which anyone may take it on again by themselves, as someone has given up on it */
  std::uint64_t from = 0;

  void fields(this auto& self, auto& visit) { visit(self.goal, self.broken, self.from); }

  [[nodiscard]] bool done() const { return goal.left == 0; }
};

struct Want; // in goals.hpp
struct Care; // in roles.hpp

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
   * without the material or the size it needs, or to make what there's no recipe for.
   * Those for the same tick happen as they came. One that can't be done when its tick comes does nothing.
   */
  bool order(const Order& order);

  /** What would come of an order if its tick came now */
  struct Preview {
    /** Those that need the world to tell are taken by order() all the same, and then do nothing */
    Refusal why = Refusal::none;
    /** The bottom left of where the door would go, for a goal */
    std::optional<Point> door;
    /** Where the hatch would, for one with two floors */
    std::optional<Point> hatch;
  };
  Preview preview(const Order& order);

  /** By number, from 1, which nobody else is ever given. Null if there's never been anybody with it, so those
   * who died are still here. */
  [[nodiscard]] const Person* person(std::uint32_t number) const;

  /** Where the main chest is, which is where the first person starts */
  [[nodiscard]] Point chestAt() const { return home; }
  /** What's in it */
  [[nodiscard]] const Hoard& chest() const { return hoard; }

  /** The food there is, and how long it will do */
  struct Food {
    /** How many people there are to feed, and how many have died */
    std::uint32_t people = 0;
    std::uint32_t dead = 0;
    /** How much there is to eat in the chest, in bags, and on the ground as far as anyone sees from the chest
     */
    std::uint64_t stored = 0;
    std::uint64_t carried = 0;
    std::uint64_t lying = 0;
    /** In how many ticks the first of them dies, if no more falls or is found, and they all eat as soon as
     * they're hungry. What's in a bag is only for whoever carries it. Nothing if there's nobody left. */
    std::optional<std::uint64_t> lasts;
  };
  /** It goes through everyone, so it's to ask now and then. */
  Food food();

  /** What everyone goes by when they choose what to do */
  struct Society {
    /** How many are alive */
    std::uint32_t people = 0;
    /** How many beds there are, and how many more there will be once every goal that someone is on is done */
    std::uint32_t beds = 0;
    std::uint32_t bedsComing = 0;
  };
  /** It goes only through the goals that someone is on. */
  Society society();

  /** What's planted and growing, by the tick each will be a tree */
  [[nodiscard]] const std::multimap<std::uint64_t, Plant>& growing() const { return plants; }

  /** The foot of the tree in a column, if there's one on the ground */
  std::optional<Point> treeIn(std::int32_t x);
  /** Where the ripe fruit is on the tree with its foot here, if there is any */
  std::optional<Point> fruitOn(Point foot);

  /** The room that a tile is in, if it's in one. A tile of a door or a hatch is in none. */
  std::optional<Room> roomAt(Point at);

  /** The society's goals, done or not, in the order they were first taken on */
  [[nodiscard]] const std::vector<Shared>& goals() const { return shared; }
  /** Those that are done, with where each is. One whose door is gone isn't, until it's put back. */
  [[nodiscard]] std::vector<Job> finished() const;

  /** Who is in a chunk */
  [[nodiscard]] const Presence::Here& in(Place place) const { return presence.in(place); }

  /** Everything the next tick depends on, as one number */
  [[nodiscard]] std::uint64_t hash() const;

  /** Everything needed to carry on later, in either build, exactly as if it had never stopped */
  [[nodiscard]] std::vector<std::uint8_t> save() const;
  /** Nothing if the save is damaged, or from another version of saves or of the generator */
  static std::optional<Sim> load(std::span<const std::uint8_t> bytes);

  /** A save in parts, so that a chunk that hasn't changed since the last one needn't be written again. This
   * is the start, and the rest is each chunk in land().changed(), in that order. */
  [[nodiscard]] std::vector<std::uint8_t> saveStart() const;
  [[nodiscard]] std::vector<std::uint8_t> saveChunk(Place place) const;
  /** Takes the parts back, joined together. They have no checksum, so whoever keeps them has to notice
   * damage.
   */
  static std::optional<Sim> loadParts(std::span<const std::uint8_t> bytes);

  /** To look at. Only orders may change it. */
  [[nodiscard]] World& land() { return world; }
  [[nodiscard]] const World& land() const { return world; }

private:
  World world;
  std::uint64_t ticks = 0;
  std::vector<Person> people;
  Point home;
  Hoard hoard;
  Presence presence;
  Search search;
  std::multimap<std::uint64_t, Order> orders; // which keeps those for one tick as they came
  std::multimap<std::uint64_t, Plant> plants;
  std::multimap<std::uint64_t, Plant> bearing; // where fruit will ripen or fall
  std::vector<Shared> shared;
  /** Which of those have any of their tiles in each chunk, walls and all, by where they are in the list. So
   * nobody has to go through them all. Worked out from the list, so it isn't hashed or saved. */
  std::unordered_map<Place, std::vector<std::uint32_t>, World::Spread> goalsIn;
  /** Who has chosen each place to meet a need at, by its x and y. They may be done with it, which othersAt()
   * looks into. It goes by their jobs, so it isn't hashed or saved. */
  std::map<std::pair<std::int32_t, std::int32_t>, std::vector<std::uint32_t>> keptFor;

  std::uint32_t living = 1; // people. It can be counted again, so it isn't hashed or saved.
  /** Who has a goal to work on, or had one, which underway() looks into. It goes by their jobs, so it isn't
   * hashed or saved either. */
  std::set<std::uint32_t> builders;
  /** And who is on each goal, by its corner and kind, which handsOn() looks into */
  std::map<std::tuple<std::int32_t, std::int32_t, Job::Kind>, std::vector<std::uint32_t>> hands;
  /** The same for who may be waiting at the chest for others to bring something, and who may be gathering */
  std::set<std::uint32_t> asking;
  std::set<std::uint32_t> gatherers;
  /** And who may be about to plant a tree */
  std::set<std::uint32_t> planters;
  /** Notes someone in those, by a job they've just been given */
  void note(const Job& job, std::uint32_t number);

  /** All but the land, and what's worked out from the rest */
  void fields(this auto& self, auto& visit) {
    visit(self.ticks, self.people, self.hoard, self.orders, self.plants, self.bearing, self.shared);
  }
  /** Whether an order makes sense, and is for a tick still to come, or why not. It goes by the order alone.
   */
  [[nodiscard]] Refusal refusal(const Order& order) const;
  /** The same for what depends on the world */
  Refusal refusalHere(const Order& order);
  /** The parts of something to build, one on another in a size, from the goal for each floor from the bottom
   * up. There's a hatch between each two, and a door at the bottom, on the side that others chose for one
   * here already, or else on the one that's open. So everyone who's told to build it agrees. */
  std::vector<Job> partsAt(std::span<const Job::Kind> floors, Point corner, Size size, Tile material);
  /** Whether the door goes on the right */
  bool opensRight(Point corner, Size size);
  /** Whether something planted that was loaded could be there */
  bool possible(const Plant& plant);
  /** The same for fruit still to come. What it's on may have been built over since. */
  [[nodiscard]] bool possibleFruit(const Plant& plant) const;
  void obey(const Order& order);
  void finish(Person& person, std::uint32_t number);
  /** Takes someone out of the world, and out of everyone else's reckoning. What they carried is left lying
   * there, but for their pickaxe. */
  void die(Person& person, std::uint32_t number);
  void choose(Person& person, std::uint32_t number);
  // Needs, which are all in needs.cpp
  /** How much of each need someone has when they join */
  [[nodiscard]] Levels arriving(std::uint32_t number) const;
  /** The needs that someone should see to now, or early, those that slow them down already. One that would
   * kill them if they left it any longer is first, and then the worst. */
  std::vector<Need> pressing(const Person& person, bool early);
  /** Whether someone has to set off now to get to where a need can be met before it kills them. Not while
   * they have some of what it takes, or see some. */
  bool mustLeave(const Person& person, Need need);
  /** Pressed is only for a need that can't wait. Passing is between two things, when they may be near a
   * better way to meet one than they'd have later, and idle is with nothing to do. */
  enum class When : std::uint8_t { pressed, passing, idle };
  /** Has someone put off what they're doing to see to a need, if it's time to and they aren't already */
  void attend(Person& person, std::uint32_t number, When when = When::pressed);
  /** The best way for someone to meet a need from where they are, and how much of it goes for the time it
   * takes */
  struct Choice {
    Job job;
    std::uint64_t worth = 0;
  };
  Choice wayFor(const Person& person, std::uint32_t number, Need need);
  /** Where to go and look for a way to meet a need when none is in sight, as a job like any other for it, but
   * at a place with nothing there yet. Nothing for one that's never lying about, or at the edge of the
   * world. */
  std::optional<Job> lookingFor(const Person& person, Need need);
  /** How much of a need would go in each tick wherever they are later, with what they carry or are about to
   * pick up, and at least as much as it goes up */
  [[nodiscard]] static std::uint32_t easesLater(const Person& person, Need need);
  /** Where some of a thing lies that someone can see. On the ground that's as far as they see trees. */
  std::vector<Point> lyingInSight(const Person& person, std::uint32_t number, Tile what);
  /** How many of a thing someone likes to have on them for their needs. None if they've nothing to do, or
   * too few slots to spare. */
  [[nodiscard]] static std::uint32_t wantsToPack(const Person& person, Tile what);
  /** Has someone at the chest leave some of the rest there, if they've no slot for that and there's some to
   * take */
  void makeRoomToPack(Person& person, std::uint32_t number);
  /** Has someone take that along, from the chest if they're at it, and then from what lies near */
  void stockUp(Person& person, std::uint32_t number);
  /** Has someone at the chest take that out of it, as far as there are any */
  void pack(Person& person);
  /** Has them put off what they're doing to pick up what they're still short of, if some lies near, with so
   * many fruit besides */
  void packUp(Person& person, std::uint32_t number, std::uint32_t besides = 0);
  /** The nearest of a thing to pick up for that, which isn't kept for others */
  std::optional<Point> nearestToPack(const Person& person, std::uint32_t number, Tile what);
  /** Whether a tile is inside a home, or anything else that was finished as a goal */
  [[nodiscard]] bool isHome(Point at) const;
  /** Whether a way to meet a need can be had somewhere, by someone who's there */
  bool holds(const Person& person, const Way& way, Point at);
  /** Keeps the place that a job to meet a need is at for someone */
  void claim(const Job& job, std::uint32_t number);
  /** Whether someone has a job to meet a need at a place, that not everyone could do there */
  [[nodiscard]] bool keeps(std::uint32_t number, Point at) const;
  /** How many others a place is kept for */
  [[nodiscard]] std::uint32_t othersAt(Point at, std::uint32_t by) const;
  /** Has someone whose first job is to meet a need do it right here, with what they carry if they can. False
   * if there's nothing here to do it with. */
  bool settle(Person& person);
  /** When they can't get to where they were going for a need: has them meet it right here, or else leave it
   * for now, and get on with the rest, slower */
  void makeDo(Person& person);
  // Roles, which are all in roles.cpp
  /** What someone with nothing to do does, once a second: rests if there's a good way to, or else takes on
   * what their role is for */
  void beIdle(Person& person, std::uint32_t number);
  /** Has them start on something that their role cares about, first what the chest has the least for */
  void takeOn(Person& person, std::uint32_t number);
  /** How much the chest has of what a role's care is for, to tell which to see to first. 0 if there's never
   * enough of it. */
  [[nodiscard]] std::uint64_t stockFor(const Care& care) const;
  /** What someone could start on for something that their role cares about, one part after another. None if
   * there's nowhere to, or they're to wait. */
  std::vector<Job> startFor(const Person& person, const Care& care);
  /** Whether there's seed around someone, or in the chest, for more than the fields around them that are
   * still to be planted. With no fields there it's always so. */
  bool hasSeedToSpare(const Person& person);
  /** The next field for someone to add: the least trouble from where they are, beside what fields they see,
   * with what it takes to level the ground, where nobody uses it. None without seed for it. */
  std::vector<Job> newField(const Person& person, const Care& care);
  /** Where people are about to plant a tree */
  std::vector<Point> treesComing();
  /** The columns that people see from one with a tree, or a young one, or where one is about to be planted */
  std::vector<std::int32_t> treesAround(std::int32_t middle);
  /** The next few trees for someone to plant: the nearest places to them that no tower or field is at, and
   * not close to other trees, with fruit for them from the chest or the ground */
  std::vector<Job> newTrees(const Person& person);
  /** Whether a field somewhere would be in the way of anything of the society's, or have no room to get past
   */
  [[nodiscard]] bool isFieldCrowded(const Job& field) const;
  /** What a builder does next, from what's to be seen around them, and nothing else: they lend a hand with
   * what's begun, add a floor to a tower, or claim the ground for another beside what there is, whichever is
   * the least trouble from where they are. None if there's nothing to do in sight. */
  std::vector<Job> building(const Person& person, const Care& care);
  /** How many have a goal among what they're to do */
  std::uint32_t handsOn(const Job& goal);
  /** A tower that stands or could: the inside of its ground floor, how big each of its floors is, what it's
   * made of if there's enough, which side its ladders are on, and how many tiles it takes to level the ground
   * for it */
  struct Tower {
    Point corner;
    Size size;
    Tile material = Tile::earth;
    bool hatchRight = false;
    /** How many it gets at most */
    std::int32_t floors = 0;
    std::int32_t work = 0;
  };
  /** The tower with the left of its inside in a column, if there's one or room for one */
  std::optional<Tower> towerAt(std::int32_t left, const Care& care);
  /** The next floor to go on a tower, or the ground to level for it. None if the last isn't done, or
   * something is in the way. */
  std::vector<Job> nextFloor(const Tower& tower, const Care& care);
  /** What to make a floor of: what its tower is meant to be, or something they can get for themselves if that
   * takes a miner and there isn't enough in the chest, next to what's being built with it around there */
  [[nodiscard]] Tile materialFor(const Job& part, const Care& care) const;
  /** One floor of a tower, and the ground to level for it, with a step outside each door */
  static Job floorOf(const Tower& tower, std::int32_t floor, const Care& care);
  static Job groundOf(const Tower& tower);
  /** What there is of a part, if it's one of the society's goals */
  [[nodiscard]] const Shared* known(const Job& part) const;
  /** Where a tower or a field could go, by its top left, on ground that nobody uses for something and that
   * can be made level, and how many tiles that takes. So many columns beside it on both sides are to be as
   * level. */
  std::optional<std::pair<Point, std::int32_t>> siteAt(std::int32_t left, Size size, std::int32_t beside);
  /** Whether a column is where a tower is, or will be */
  [[nodiscard]] bool isBuiltUp(Point at) const;
  /** One of the society's goals for someone with a role to see to before anything new: the nearest around
   * them that isn't as it should be, and has work for one more. Not one that takes what a miner has to bring
   * first. */
  std::optional<Job> unfinished(const Person& person);
  /** How much is missing of what a goal needs, and whether some of that takes what only miners bring, with
   * none in the chest */
  struct Missed {
    std::uint32_t count = 0;
    bool waits = false;
  };
  Missed missedBy(const Job& goal);
  /** Gives someone a goal, after whatever else they have to do. From then on it's the society's too, in place
   * of any that can't be so together with it. */
  void pursue(Person& person, std::uint32_t number, Job goal);
  /** Every goal that someone is on, once each */
  std::vector<Job> underway();
  /** Goes on with that job, if they're where it's to be done. False once they've had all it can give, or if
   * there turns out to be nothing there. */
  bool meet(Person& person);
  // The mine, which is all in mines.cpp
  /** A part of it, and how many steps it is from the top of the mine to where it begins */
  struct Reached {
    Job part;
    std::int32_t away = 0;
  };
  /** The ways that are done and are for everyone, and the parts that could be added to them next */
  struct Mine {
    std::vector<Reached> done;
    std::vector<Reached> next;
  };
  /** It goes from one part to the next, so it costs what the mine is, and not what the world is. */
  Mine mine();
  /** Where a mine could start, by the first tile of its shaft */
  std::optional<Point> pitHead();
  /** What a miner does by themselves: fetches what builders are waiting for, or else what's worth most for
   * the time it takes, or adds to the mine to look for it */
  std::vector<Job> mining(const Person& person);
  /** The ways from a part of the mine to next to a tile, in the mix that takes the least time, digging and
   * walking. None if they can just dig there. */
  std::vector<Job> linkTo(const Job& part, Point to, std::uint32_t judgment);
  /** The nearest tile of the mine that someone could see, if they aren't in it. Only what's done counts. */
  [[nodiscard]] std::optional<Point> nearestWay(const Person& person) const;
  /** Whether someone else is on their way to dig a tile for what it is */
  [[nodiscard]] bool isSought(Point at) const;
  /** What they've had from it since they began */
  void ease(Person& person, std::uint32_t number);
  /** Takes away what someone has just had, for a way that's used up */
  void useUp(Person& person, const Way& way, Point at, std::uint32_t number);
  /** Done with the tile they were digging, or it can't be done, which for a room leaves the rest of it */
  void next(Person& person);
  /** When their first job can't be done. If it was a need, what it was for goes too. */
  void giveUp(Person& person);
  /** Puts what someone carries in the chest. If they're only there to make room they keep their ladders, and
   * in the middle of clearing something, a few tiles for its floor. If it's the last of what they were to
   * gather, they're done with that too. */
  void unload(Person& person, std::uint32_t number);
  /** Whether something can be put in a tile, with nothing dug or taken down first */
  bool vacant(Point at);
  /** Whether there's what a thing needs around it to stay up: a floor under all of it, or for a torch, any
   * floor or wall beside it, or a wall behind */
  bool holdsUp(Tile thing, Point at);
  /** Adds one to the society's goals */
  void share(const Shared& goal);
  /** Lists one by the chunks it's in, and if it isn't as it should be, with those */
  void list(std::uint32_t which);
  /** Lists them all again, as when some are gone the rest have moved up */
  void listAll();
  /** Forgets those of some of the society's goals that can't be together with a new one */
  void makeWayFor(const Job& goal);
  /** Those that may have a tile in a rectangle, from its top left to its bottom right, in order */
  [[nodiscard]] std::vector<std::uint32_t> goalsNear(Point first, Point last) const;
  [[nodiscard]] std::vector<std::uint32_t> goalsNear(const Job& goal) const;
  /** Those that may have one in the same chunk */
  [[nodiscard]] std::span<const std::uint32_t> goalsAt(Point at) const;
  /** Notes that a goal is done, so that others go around it, and gather nothing from it */
  void remember(const Job& goal);
  /** Looks into every goal that was done where something has changed since the last tick */
  void inspect();
  /** Takes down a thing, into someone's bag if there's room */
  void takeDown(Person& person, Point at);
  /** How long the tile that a job is for takes to dig, or the thing there takes to come down, or 0 if there's
   * nothing to do */
  std::uint32_t workAt(const Job& job, Point at);
  /** Whether something could be placed somewhere, if anyone had it, and the same for a wall behind */
  bool hasSpot(Tile what, Point at);
  bool hasWallSpot(Point at);
  /** Whether there's a door with its bottom left here, and whether a goal has all of its own */
  bool isDoor(Point at);
  bool hasDoors(const Job& goal);
  /** The part that a goal is got to through, by a hatch or a ladder in its floor, or for a mine, the one that
   * it leads on from, if the society has one there */
  [[nodiscard]] const Shared* partBefore(const Job& part) const;
  /** Where to go in from outside to get to a goal: the first door of the lowest part. With none
   * it's the hatch in its floor. */
  [[nodiscard]] Point wayIn(const Job& goal) const;
  /** Whether that's to the right of it */
  [[nodiscard]] bool isFromRight(const Job& goal) const { return wayIn(goal).x > goal.corner.x; }
  /** What to do next towards someone's first job, which is a goal */
  struct Next {
    /** Wait is for others who are on the rest of it, and stuck is when there's no more they can do */
    enum class What : std::uint8_t { step, wait, done, stuck };
    What what;
    Job step{};
    /** What they couldn't get, if that's why there's no more */
    Tile lacks = Tile::air;
  };
  Next nextStep(Person& person, std::uint32_t number);
  /** A step that can be done by going to some tile, with an open way there */
  struct Near {
    Job job;
    Point from;
  };
  /** Which of some steps can be done from nearest by, if any can, or of all that can, the furthest away from
   * somewhere */
  std::optional<Near> nearest(const Person& person, std::span<const Job> jobs,
                              std::optional<Point> awayFrom = std::nullopt);
  /** That step, or the walk to where it can be done from */
  Next stepTo(const Person& person, const Near& near);
  /** The same as nextStep(), but for tidying up */
  Next towards(Person& person, std::uint32_t number);
  /** Once they're done with a goal or have given up, they take back the ladders they left around it */
  Next tidyUp(Person& person, std::uint32_t number);
  /** Remembers what someone has just put down on their way, if they're to take it back, which is all that's
   * above ground. Below it a tile looks like it was always there, and a ladder is mostly the way out of a
   * pit, that others need too. */
  void litterWith(Person& person, Point at);
  /** Has someone with nothing to do take back the last of what they put down to get somewhere that they can
   * walk to, and forget what they can't. What's in a part of a structure by now stays, whoever else uses the
   * rest. */
  void tidyWay(Person& person, std::uint32_t number);
  /** A ladder in a room being built that they could use again, which nobody is on, and not the one in a
   * column
   */
  std::optional<Near> spareLadder(const Person& person, std::uint32_t number, const Job& goal,
                                  std::int32_t column);
  /** What isn't as a goal wants it: the jobs that would make it so, and how much there is in all, as some of
   * it can't be seen to until something else has been */
  struct Lack {
    std::vector<Job> jobs;
    std::uint32_t count = 0;
    /** Whether any of it is needed */
    bool needed = false;
  };
  void addLack(const Job& goal, const Want& want, Lack& lack);
  /** Whether there's a ladder here that goes up to a hatch, or is a shaft's, so it's meant to stay */
  bool stays(Point at);
  /** The ladders around what a goal is for that someone put there, but for those meant to stay,
   * and those on the only way from the door to the chest */
  std::vector<Point> strayLadders(const Job& goal, std::uint32_t by);
  /** Whether everything that a goal needs is so */
  bool achieved(const Job& goal);
  /** The next step to getting some of a material: make it, fetch it, or get what it's made from first. They
   * go for wood and earth themselves, and wait at the chest for others to bring what takes a pickaxe.
   * If they know of no way, or it would take waiting and they won't, what it is that can't be had. */
  std::expected<Job, Tile> obtain(const Person& person, Tile what, bool waits);
  /** The steps that others around a goal are on */
  [[nodiscard]] std::vector<Job> claims(const Job& goal, std::uint32_t by) const;
  /** Whether a job to place something could be done now, by someone in the right spot */
  bool canPlace(const Person& person, const Job& job);
  /** Where the floor is missing under the tile they've just cleared, if it's in the last row */
  std::optional<Point> holeUnder(const Job& job);
  /** What someone is working on for their first job: the tile itself, or a hole to fill in the floor under
   * it. With nothing to fill one with they leave it for now. When they come back, they take a tile from the
   * walls or a low roof first, and never from the floor. */
  struct Aim {
    Point at;
    bool hole = false;
    bool hopeless = false;
  };
  Aim aim(const Person& person);
  /** Whether a tile could be placed somewhere empty, without the chest, a trunk, a ladder or a thing in it */
  bool fills(Point at);
  /** Whether someone making a way could place a tile here, either where they stand, to end up on top of it,
   * or as the floor of their next step. If someone is only passing through, they can wait for them. A ladder
   * goes where they stand. */
  bool canBuild(const Person& person, std::uint32_t number, Point at, Tile what);
  /** Where someone making a way needs a tile or a ladder before their next step, if they do */
  struct Missing {
    Point at;
    Tile what;
  };
  std::optional<Missing> missing(const Person& person);
  /** Whether anyone else is in the way of a tile being placed. Those who stay put where the one placing it
   * stands aren't, as they come up with it. */
  [[nodiscard]] bool taken(Point at, std::uint32_t by) const { return stayIn(at, by) || passThrough(at, by); }
  [[nodiscard]] bool stayIn(Point at, std::uint32_t by) const;
  /** Whether anyone else is on their way into a tile or out of it, which is soon over */
  [[nodiscard]] bool passThrough(Point at, std::uint32_t by) const;
  /** Whether it's so of anyone who could be in a tile, or on their way in */
  template <typename Is> [[nodiscard]] bool anyoneNear(Point at, const Is& is) const;
  /** Moves everyone in a tile that someone has just placed to the top of it */
  void lift(Point at, std::uint32_t by);
  /** Whether there's a workbench near enough to use */
  bool nearBench(Point at);
  /** Whether there's ore for a better pickaxe, on them or in the chest, and they've no bench to make it at */
  [[nodiscard]] bool wantsBench(const Person& person) const;
  /** Where someone could put down a workbench to make a better pickaxe than they can without, if they have
   * all it takes */
  std::optional<Point> spotForBench(const Person& person);
  /** Goes on with making a pickaxe at a bench of their own. False once there's nothing left to do. */
  bool craft(Person& person, std::uint32_t number);
  /** Whether they could make a pickaxe if only they had the wood, and it's time to go for some. A bench they
   * want takes more. */
  [[nodiscard]] bool wantsWood(const Person& person) const;
  /** The highest tile that has to be open for something planted here to be under open sky */
  [[nodiscard]] std::int32_t skyOver(Point at) const;
  /** What someone does next to get so many grain for a field: takes more where they've just had some, or with
   * none, goes to the chest or to wild grain, or walks on to look for that. Nothing if they've enough to go
   * and plant, or there's nowhere left to look, or what there is is far and it isn't worth that. */
  std::optional<Job> seedFor(const Person& person, std::uint32_t needed, bool far);
  /** The nearest ripe grain that grew by itself and is in nobody's field, within so many columns */
  std::optional<Point> nearestWild(Point from, std::int32_t within);
  /** Whether fruit can be planted somewhere, or one there can grow: in earth, under open sky, and not too
   * near another tree */
  bool canGrow(Point at);
  /** The same for grain, which can be side by side */
  bool canSow(Point at);
  /** Makes trees of what was planted, once its time has come. One with something in its way tries again
   * later.
   */
  void growPlants();
  /** Has fruit come where there are only leaves now, after a while, or what's ripe there fall */
  void bearLater(Point at, std::uint32_t by);
  /** Ripens the fruit whose time has come, or drops it, unless there's enough on the ground already */
  void bearFruit();
  /** Once some of what lay in a tile is gone, the tree over it can drop more */
  void stir(Point at, std::uint32_t by);
  /** Has someone pick up what lies loose in a tile, of a material, or of anything for air */
  void takeUp(Person& person, std::uint32_t number, Point at, Tile what = Tile::air,
              std::uint32_t most = UINT32_MAX);
  /** Has someone who comes to a tile pick up what lies there, as far as they've room. Not food, which may be
   * kept for others, and which they go for when they want it. */
  void collect(Person& person, std::uint32_t number);
  /** Gives someone what a plant in a tile gives, or leaves it lying there if they've no room: what was
   * planted, or a harvest of ripe grain */
  void unplant(Person& person, Point at, Tile grew);
  /** Takes what's no longer planted there off the list */
  void uproot(Point at);
  /** Where the nearest of something lies that isn't kept for others, within so many tiles each way */
  std::optional<Point> nearestLying(Point from, std::int32_t within, Tile what, std::uint32_t number);
  /** Has someone who has just cut a tree plant another in its place, or near it if they can't there, but not
   * where they've something else to do. If they've no fruit they pick one up first, and some to take along
   * too. */
  void replant(Person& person, std::uint32_t number, Point cut);
  /** Where a tree would stand in a column, on the ground as it is now */
  Point footIn(std::int32_t x);
  /** The foot of the nearest tree, if there's one not too far off */
  std::optional<Point> nearestTree(Point from);
  /** Some ground further from the chest than this, to walk to and look again from. Nothing only at the edge
   * of the world. */
  std::optional<Point> furtherOut(Point from);
  /** The nearest tree, or with none in sight, some of that ground */
  std::optional<Point> towardsTrees(Point from);
  /** Whether someone gathering wood is still on their way to such ground */
  bool isLooking(const Person& person);
  /** How long what's in a tile takes to dig, by hand and in the light, or 0 if it can't be. Nobody digs what
   * the main chest stands on, as it can't be moved, and nobody could eat from it without a floor there. */
  std::uint32_t digsIn(Point at);
  [[nodiscard]] bool isUnderChest(Point at) const { return at == Point{home.x, home.y + 1}; }
  /** Whether there's something solid there that can be dug */
  bool canDig(Point at);
  /** Makes sure that someone gathering wood is after a tree that's there, or if it's to build with, on their
   * way to look for one. False if they've enough, or there are none. */
  bool findTree(Person& person);
  /** Whether some of a material can be taken from where it is without spoiling anything: nobody put it there,
   * it isn't in what anyone is building or under a house, right by the chest, or holding something up */
  bool isLoose(Tile what, Point at);
  /** The nearest of those that someone can see */
  std::optional<Point> nearestLoose(const Person& person, Tile what);
  /** Makes sure that someone gathering a material is after some that's there, or else on their way to look
   * for it: up to the surface for earth, and deeper for the rest. False if there's nowhere left to look. */
  bool seek(Person& person);
  /** The job of someone who has come to the chest for what others are to bring, and is waiting for it, or was
   * until they went to see to a need. Null if they aren't. */
  const Job* waitsFor(const Person& person);
  /** What others are waiting for that nobody is after yet, the first of them first */
  std::optional<Tile> wanted();
  /** Takes what's needed for the next pickaxes out of the chest */
  void restock(Person& person);
  /** Takes down the rest of a tree, from what was just cut, into someone's bag. Its fruit falls to the ground
   * on both sides. */
  void fell(Person& person, std::uint32_t number, Point cut);
  /** Someone building who has just stepped off the top of a ladder of their own takes it with them. Only on
   * the side of the room away from its door, as they'd have no way back to it from there, and it isn't
   * anyone's way in. */
  void pullUp(Person& person, std::uint32_t number, Point from);
  /** Takes down a ladder, both ways from a tile where there's none of it any more, as far as there's room in
   * someone's bag
   */
  void lower(Person& person, std::uint32_t number, Point dug);
  /** Starts on digging a tile, or on a trip to the chest if there's no room for it. If it's rock and they've
   * no pickaxe, they make one first, or go to unload if there's no slot for it, or go for wood. */
  void startDigging(Person& person, Point at);
  /** Whether someone is building out of sight of the chest, so that it's too far to go there for room */
  [[nodiscard]] bool buildsFar(const Person& person) const;
  /** Lets go of what someone who builds has more of than they need, where they are, for anyone to pick up.
   * Whether there was any. */
  bool shed(Person& person);
  /** Puts off what they're doing for a trip to the chest, to make room. They set off next tick. */
  void goUnload(Person& person) const;
  /** The way to someone's first job, or nothing if they give up on it */
  std::optional<std::vector<Step>> look(Person& person, std::uint32_t number);
  /** Has someone who's about to work in the dark put up a torch first, or make some, if they can and it would
   * save them enough time. False if they're to go on as they are. */
  bool lightUp(Person& person);
  /** How many ticks of digging someone has been told to do that a torch where they are would light */
  std::uint32_t workNear(const Person& person);
  /** Work takes longer than that in the dark, but for making a way, or for someone who's tired, say */
  void begin(Person& person, Person::Doing doing, Point to, std::uint32_t lasting);
};

}
