// What TypeScript can call. src/core.ts has the other side.
#include "sim.hpp"

#include <emscripten/emscripten.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

struct Handle {
  core::Sim sim;
  std::array<core::Tile, 2 * core::chunkTiles> seen{}; // what sim_look last gave
  // And sim_person, sim_everyone, sim_plan, sim_carried, sim_chest, sim_food, sim_society, sim_crowd,
  // sim_things, sim_piles, sim_enclosed, sim_preview or sim_changed
  std::vector<std::int32_t> crowd{};
  std::vector<std::uint8_t> saved{}; // and sim_save, sim_save_start or sim_save_chunk
};

std::vector<std::uint8_t> incoming; // a save on its way in

/** Their number, what they're doing, where they are and are going or digging, how far through it is, how many
 * jobs they have, how many things they carry, their tool and their role. Then for each need, how much of it
 * there is, as a percentage of what has them see to it. */
void describe(Handle& handle, std::uint32_t number, const core::Person& person) {
  const auto small = [](std::uint64_t count) { return static_cast<std::int32_t>(count); };
  const std::array<std::int32_t, 12> numbers{small(number),
                                             static_cast<std::int32_t>(person.doing),
                                             person.at.x,
                                             person.at.y,
                                             person.to.x,
                                             person.to.y,
                                             small(handle.sim.now() - person.start),
                                             small(person.end - person.start),
                                             small(person.jobs.size()),
                                             small(person.carried.total()),
                                             static_cast<std::int32_t>(person.carried.tool()),
                                             static_cast<std::int32_t>(person.role)};
  handle.crowd.insert(handle.crowd.end(), numbers.begin(), numbers.end());
  for (std::size_t i = 0; i < core::needs.size(); ++i) {
    const auto need = static_cast<core::Need>(i);
    handle.crowd.push_back(
        small(std::uint64_t{person.levels.of(need, handle.sim.now())} * 100 / core::kind(need).presses));
  }
}

template <typename Named> void addNames(std::string& line) {
  for (std::uint8_t i = 0; i <= static_cast<std::uint8_t>(core::lastNamed<Named>()); ++i) {
    (line += ' ') += nameOf(static_cast<Named>(i));
  }
}

}

extern "C" {

EMSCRIPTEN_KEEPALIVE Handle* sim_new(std::uint64_t seed) { return new Handle{core::Sim(seed), {}}; }
EMSCRIPTEN_KEEPALIVE void sim_free(Handle* handle) { delete handle; }
/** Writes a save, and returns how long it is. sim_saved is where. */
EMSCRIPTEN_KEEPALIVE std::uint32_t sim_save(Handle* handle) {
  handle->saved = handle->sim.save();
  return static_cast<std::uint32_t>(handle->saved.size());
}
EMSCRIPTEN_KEEPALIVE const std::uint8_t* sim_saved(const Handle* handle) { return handle->saved.data(); }
/** The same for the start of a save in parts, and then for each chunk that sim_changed lists */
EMSCRIPTEN_KEEPALIVE std::uint32_t sim_save_start(Handle* handle) {
  handle->saved = handle->sim.saveStart();
  return static_cast<std::uint32_t>(handle->saved.size());
}
EMSCRIPTEN_KEEPALIVE std::uint32_t sim_save_chunk(Handle* handle, std::int32_t x, std::int32_t y) {
  handle->saved = handle->sim.saveChunk({x, y});
  return static_cast<std::uint32_t>(handle->saved.size());
}
/** How many chunks have been changed, then where each is and how many times, in the order they're saved */
EMSCRIPTEN_KEEPALIVE const std::int32_t* sim_changed(Handle* handle) {
  const auto& land = std::as_const(handle->sim).land();
  const auto places = land.changed();
  auto& changed = handle->crowd;
  changed = {static_cast<std::int32_t>(places.size())};
  for (const auto place : places) {
    changed.insert(changed.end(), {place.x, place.y, static_cast<std::int32_t>(land.changes(place))});
  }
  return changed.data();
}
/** Makes room for a save to be copied into, for sim_load or sim_load_parts to use */
EMSCRIPTEN_KEEPALIVE std::uint8_t* sim_room(std::uint32_t size) {
  incoming.resize(size);
  return incoming.data();
}
/** Null if the save is refused */
EMSCRIPTEN_KEEPALIVE Handle* sim_load() {
  const auto bytes = std::exchange(incoming, {});
  auto sim = core::Sim::load(bytes);
  return sim ? new Handle{std::move(*sim), {}} : nullptr;
}
/** The same for one in parts, joined together */
EMSCRIPTEN_KEEPALIVE Handle* sim_load_parts() {
  const auto bytes = std::exchange(incoming, {});
  auto sim = core::Sim::loadParts(bytes);
  return sim ? new Handle{std::move(*sim), {}} : nullptr;
}
EMSCRIPTEN_KEEPALIVE void sim_tick(Handle* handle, std::uint32_t times) {
  for (std::uint32_t i = 0; i < times; ++i) handle->sim.tick();
}
EMSCRIPTEN_KEEPALIVE std::uint64_t sim_now(const Handle* handle) { return handle->sim.now(); }
EMSCRIPTEN_KEEPALIVE bool sim_order(Handle* handle, std::uint64_t tick, std::uint32_t person,
                                    core::Order::Kind kind, std::int32_t x, std::int32_t y,
                                    core::Tile material, std::int32_t wide, std::int32_t tall,
                                    core::Role role) {
  return handle->sim.order({tick, person, kind, {x, y}, material, {wide, tall}, role});
}
/** What would come of an order: why it would be refused, whether it has a door, and where that would go, and
 * the same for a hatch */
EMSCRIPTEN_KEEPALIVE const std::int32_t* sim_preview(Handle* handle, std::uint64_t tick, std::uint32_t person,
                                                     core::Order::Kind kind, std::int32_t x, std::int32_t y,
                                                     core::Tile material, std::int32_t wide,
                                                     std::int32_t tall, core::Role role) {
  const auto found = handle->sim.preview({tick, person, kind, {x, y}, material, {wide, tall}, role});
  const auto door = found.door.value_or(core::Point{});
  const auto hatch = found.hatch.value_or(core::Point{});
  handle->crowd = {static_cast<std::int32_t>(found.why),
                   found.door ? 1 : 0,
                   door.x,
                   door.y,
                   found.hatch ? 1 : 0,
                   hatch.x,
                   hatch.y};
  return handle->crowd.data();
}
/** The kinds of order and what each takes, one to a line, then the names of the tiles, the things and their
 * sizes, then the names of the kinds of job, of what someone can be doing, of the reasons
 * to refuse an order and of the roles, for a test that src/core.ts has
 * the same */
EMSCRIPTEN_KEEPALIVE const char* sim_definitions() {
  static const std::string text = [] {
    std::string lines;
    for (const auto& kind : core::orderKinds) {
      lines += kind.name;
      if (kind.person) lines += " person";
      if (kind.tile) lines += " tile";
      if (kind.material) lines += " material";
      if (kind.size) lines += " size";
      if (kind.role) lines += " role";
      lines += '\n';
    }
    lines += "tiles";
    for (const auto& tile : core::kinds) (lines += ' ') += tile.name;
    lines += "\nthings";
    for (const auto& tile : core::kinds) {
      if (tile.wide == 0) continue;
      (lines += ' ') += tile.name;
      lines += ':' + std::to_string(tile.wide) + 'x' + std::to_string(tile.tall);
    }
    lines += "\njobs";
    addNames<core::Job::Kind>(lines);
    lines += "\ndoing";
    addNames<core::Person::Doing>(lines);
    lines += "\nrefusals";
    addNames<core::Refusal>(lines);
    lines += "\nroles";
    addNames<core::Role>(lines);
    lines += "\ntools";
    addNames<core::Tool>(lines);
    lines += "\nrecipes";
    for (const auto& recipe : core::recipes) (lines += ' ') += core::kind(recipe.makes).name;
    lines += "\nneeds";
    for (std::size_t i = 0; i < core::needs.size(); ++i) {
      const auto& need = core::needs.at(i);
      (lines += ' ') += need.name;
      (lines += ':') += nameOf(core::actionFor(static_cast<core::Need>(i)));
      for (const auto& way : need.ways) (lines += ':') += way.name;
    }
    return lines;
  }();
  return text.c_str();
}
EMSCRIPTEN_KEEPALIVE std::uint64_t sim_hash(const Handle* handle) { return handle->sim.hash(); }
EMSCRIPTEN_KEEPALIVE std::uint64_t sim_land_hash(Handle* handle, std::int32_t x, std::int32_t y,
                                                 std::int32_t wide, std::int32_t tall) {
  return handle->sim.land().landHash({x, y}, wide, tall);
}
/** One chunk's fronts, then its walls behind */
EMSCRIPTEN_KEEPALIVE const core::Tile* sim_look(Handle* handle, std::int32_t x, std::int32_t y) {
  std::as_const(handle->sim).land().look({x, y}, handle->seen);
  return handle->seen.data();
}
/** The things with their bottom left in a chunk: how many, then for each what it is and where that is */
EMSCRIPTEN_KEEPALIVE const std::int32_t* sim_things(Handle* handle, std::int32_t x, std::int32_t y) {
  const auto found = std::as_const(handle->sim).land().things({x, y});
  auto& things = handle->crowd;
  things = {static_cast<std::int32_t>(found.size())};
  for (const auto& thing : found) {
    things.insert(things.end(), {static_cast<std::int32_t>(thing.what), thing.x, thing.y});
  }
  return things.data();
}
/** What lies loose in a chunk: how many piles, then for each what it is, where, and how many there are */
EMSCRIPTEN_KEEPALIVE const std::int32_t* sim_piles(Handle* handle, std::int32_t x, std::int32_t y) {
  const auto found = std::as_const(handle->sim).land().piles({x, y});
  auto& piles = handle->crowd;
  piles = {static_cast<std::int32_t>(found.size())};
  for (const auto& [what, across, down, count] : found) {
    piles.insert(piles.end(),
                 {static_cast<std::int32_t>(what), across, down, static_cast<std::int32_t>(count)});
  }
  return piles.data();
}
/** The room a tile is in, or null if it's in none: how many doors, hatches, beds and torches it has and how
 * many tiles, then where each of those is */
EMSCRIPTEN_KEEPALIVE const std::int32_t* sim_enclosed(Handle* handle, std::int32_t x, std::int32_t y) {
  const auto found = handle->sim.roomAt({x, y});
  if (!found) return nullptr;
  auto& room = handle->crowd;
  room = {static_cast<std::int32_t>(found->doors), static_cast<std::int32_t>(found->hatches),
          static_cast<std::int32_t>(found->beds), static_cast<std::int32_t>(found->torches),
          static_cast<std::int32_t>(found->tiles.size())};
  for (const auto& tile : found->tiles) room.insert(room.end(), {tile.x, tile.y});
  return room.data();
}
/** How many times a chunk has been changed, to tell whether to look again */
EMSCRIPTEN_KEEPALIVE std::uint32_t sim_changes(const Handle* handle, std::int32_t x, std::int32_t y) {
  return handle->sim.land().changes({x, y});
}
/** The numbers of describe(), or null if there's nobody with that number */
EMSCRIPTEN_KEEPALIVE const std::int32_t* sim_person(Handle* handle, std::uint32_t number) {
  const auto* person = handle->sim.person(number);
  if (person == nullptr) return nullptr;
  handle->crowd.clear();
  describe(*handle, number, *person);
  return handle->crowd.data();
}
/** How many people there have ever been, and then each of them, the dead too */
EMSCRIPTEN_KEEPALIVE const std::int32_t* sim_everyone(Handle* handle) {
  auto& crowd = handle->crowd;
  crowd.assign(1, 0);
  for (std::uint32_t number = 1; const auto* person = handle->sim.person(number); ++number) {
    describe(*handle, number, *person);
    ++crowd[0];
  }
  return crowd.data();
}
/** What someone means to do, or null if there's nobody with that number: how many steps and jobs there are,
 * the fewest steps there have been left to what they're digging towards, or -1, their tries, how many ticks
 * they've waited for someone in the way, and how far they see. Then the last goal they gave up on: the tick,
 * or 0 for none, its kind, its top left, and what they couldn't get for it, or air. Then how many percent
 * longer work takes them for their needs. Then where each step is, the next one first, and for each job its
 * kind, where it is, its material, its size, or 0 and 0, and which way of meeting a need it is. One with a
 * size is where its top left is. */
EMSCRIPTEN_KEEPALIVE const std::int32_t* sim_plan(Handle* handle, std::uint32_t number) {
  const auto* person = handle->sim.person(number);
  if (person == nullptr) return nullptr;
  auto& plan = handle->crowd;
  plan = {static_cast<std::int32_t>(person->path.size()),
          static_cast<std::int32_t>(person->jobs.size()),
          static_cast<std::int32_t>(person->closest),
          static_cast<std::int32_t>(person->tries),
          static_cast<std::int32_t>(person->waited),
          person->sight,
          static_cast<std::int32_t>(person->gaveUp.tick),
          static_cast<std::int32_t>(person->gaveUp.goal),
          person->gaveUp.at.x,
          person->gaveUp.at.y,
          static_cast<std::int32_t>(person->gaveUp.lacks),
          static_cast<std::int32_t>(person->levels.slower(handle->sim.now()))};
  for (auto step = person->path.rbegin(); step != person->path.rend(); ++step) {
    plan.insert(plan.end(), {step->at.x, step->at.y});
  }
  for (const auto& job : person->jobs) {
    const auto at = job.size.wide > 0 ? job.corner : job.at;
    plan.insert(plan.end(), {static_cast<std::int32_t>(job.kind), at.x, at.y,
                             static_cast<std::int32_t>(job.material), job.size.wide, job.size.tall, job.way});
  }
  return plan.data();
}
/** What someone has on them, or null if there's nobody with that number: how many slots they have, how
 * many things fit in one, their tool, how many uses it has left and had when new, and how many slots have
 * something else in them, then for each of those its material and how many there are. A pickaxe takes up a
 * slot too. */
EMSCRIPTEN_KEEPALIVE const std::int32_t* sim_carried(Handle* handle, std::uint32_t number) {
  const auto* person = handle->sim.person(number);
  if (person == nullptr) return nullptr;
  const auto stacks = person->carried.stacks();
  auto& carried = handle->crowd;
  carried = {static_cast<std::int32_t>(person->carried.size()),
             static_cast<std::int32_t>(core::mostInSlot),
             static_cast<std::int32_t>(person->carried.tool()),
             static_cast<std::int32_t>(person->carried.uses()),
             static_cast<std::int32_t>(core::kind(person->carried.tool()).uses),
             static_cast<std::int32_t>(stacks.size())};
  for (const auto& stack : stacks) {
    carried.insert(carried.end(),
                   {static_cast<std::int32_t>(stack.what), static_cast<std::int32_t>(stack.count)});
  }
  return carried.data();
}
/** How many of each kind of tile are in the main chest, in the order of their numbers */
EMSCRIPTEN_KEEPALIVE const std::int32_t* sim_chest(Handle* handle) {
  auto& counts = handle->crowd;
  counts.clear();
  for (std::size_t tile = 0; tile < core::kinds.size(); ++tile) {
    counts.push_back(static_cast<std::int32_t>(handle->sim.chest().count(static_cast<core::Tile>(tile))));
  }
  return counts.data();
}
/** How many people there are and how many have died, how much food is in the chest, in bags and on the
 * ground around the chest, and in how many ticks the first of them starves if there's no more, or -1 if
 * there's nobody left */
EMSCRIPTEN_KEEPALIVE const std::int32_t* sim_food(Handle* handle) {
  const auto food = handle->sim.food();
  handle->crowd = {
      static_cast<std::int32_t>(food.people), static_cast<std::int32_t>(food.dead),
      static_cast<std::int32_t>(food.stored), static_cast<std::int32_t>(food.carried),
      static_cast<std::int32_t>(food.lying),  food.lasts ? static_cast<std::int32_t>(*food.lasts) : -1};
  return handle->crowd.data();
}
/** How many people the society has, how many beds, and how many more beds someone is seeing to */
EMSCRIPTEN_KEEPALIVE const std::int32_t* sim_society(Handle* handle) {
  const auto now = handle->sim.society();
  handle->crowd = {static_cast<std::int32_t>(now.people), static_cast<std::int32_t>(now.beds),
                   static_cast<std::int32_t>(now.bedsComing)};
  return handle->crowd.data();
}
/** Everyone in a rectangle of chunks, and the main chest: how many people, whether the chest is there too,
 * then the numbers of describe() for each, then for the chest where it is and how many things are in it */
EMSCRIPTEN_KEEPALIVE const std::int32_t* sim_crowd(Handle* handle, std::int32_t x, std::int32_t y,
                                                   std::int32_t wide, std::int32_t tall) {
  const auto& sim = handle->sim;
  auto& crowd = handle->crowd;
  crowd.assign(2, 0);
  for (auto down = y; down < y + tall; ++down) {
    for (auto across = x; across < x + wide; ++across) {
      const auto& here = sim.in({across, down});
      crowd[0] += static_cast<std::int32_t>(here.people.size());
      for (const auto number : here.people) describe(*handle, number, *sim.person(number));
    }
  }
  const auto at = sim.chestAt();
  const auto place = core::World::placeOf(at.x, at.y);
  if (place.x >= x && place.x < x + wide && place.y >= y && place.y < y + tall) {
    crowd[1] = 1;
    crowd.insert(crowd.end(), {at.x, at.y, static_cast<std::int32_t>(sim.chest().total())});
  }
  return crowd.data();
}
}
