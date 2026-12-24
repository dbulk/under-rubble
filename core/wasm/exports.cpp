// What TypeScript can call. src/core.ts has the other side.
#include "sim.hpp"

#include <emscripten/emscripten.h>

#include <array>
#include <vector>

namespace {

struct Handle {
  core::Sim sim;
  std::vector<core::Tile> seen;         // what sim_look last gave
  std::array<std::int32_t, 8> person{}; // and sim_person
};

}

extern "C" {

EMSCRIPTEN_KEEPALIVE Handle* sim_new(std::uint64_t seed) { return new Handle{core::Sim(seed), {}}; }
EMSCRIPTEN_KEEPALIVE void sim_free(Handle* handle) { delete handle; }
EMSCRIPTEN_KEEPALIVE void sim_tick(Handle* handle, std::uint32_t times) {
  for (std::uint32_t i = 0; i < times; ++i) handle->sim.tick();
}
EMSCRIPTEN_KEEPALIVE std::uint64_t sim_now(const Handle* handle) { return handle->sim.now(); }
EMSCRIPTEN_KEEPALIVE bool sim_order(Handle* handle, std::uint64_t tick, std::uint32_t person,
                                    core::Order::Kind kind, std::int32_t x, std::int32_t y) {
  return handle->sim.order({tick, person, kind, {x, y}});
}
EMSCRIPTEN_KEEPALIVE std::uint64_t sim_hash(const Handle* handle) { return handle->sim.hash(); }
EMSCRIPTEN_KEEPALIVE std::uint64_t sim_land_hash(Handle* handle, std::int32_t x, std::int32_t y,
                                                 std::int32_t wide, std::int32_t tall) {
  return handle->sim.land().landHash({x, y}, wide, tall);
}
/** One chunk's fronts, then its walls behind */
EMSCRIPTEN_KEEPALIVE const core::Tile* sim_look(Handle* handle, std::int32_t x, std::int32_t y) {
  const auto& chunk = handle->sim.land().chunk({x, y});
  handle->seen.resize(2 * core::chunkTiles);
  for (std::size_t at = 0; at < core::chunkTiles; ++at) {
    handle->seen[at] = chunk.front.get(at);
    handle->seen[core::chunkTiles + at] = chunk.back.get(at);
  }
  return handle->seen.data();
}
/** What they're doing, where they are and are going or digging, how far through it is, and how many jobs they
 * have */
EMSCRIPTEN_KEEPALIVE const std::int32_t* sim_person(Handle* handle, std::uint32_t number) {
  const auto* person = handle->sim.person(number);
  if (person == nullptr) return nullptr;
  const auto ticks = [](std::uint64_t count) { return static_cast<std::int32_t>(count); };
  handle->person = {static_cast<std::int32_t>(person->doing),
                    person->at.x,
                    person->at.y,
                    person->to.x,
                    person->to.y,
                    ticks(handle->sim.now() - person->start),
                    ticks(person->end - person->start),
                    ticks(person->jobs.size())};
  return handle->person.data();
}
}
