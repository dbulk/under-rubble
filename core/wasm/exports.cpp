// What TypeScript can call. src/core.ts has the other side.
#include "sim.hpp"

#include <emscripten/emscripten.h>

using core::Sim;

extern "C" {

EMSCRIPTEN_KEEPALIVE Sim* sim_new(std::uint64_t seed) { return new Sim(seed); }
EMSCRIPTEN_KEEPALIVE void sim_free(Sim* sim) { delete sim; }
EMSCRIPTEN_KEEPALIVE void sim_tick(Sim* sim, std::uint32_t times) {
  for (std::uint32_t i = 0; i < times; ++i) sim->tick();
}
EMSCRIPTEN_KEEPALIVE void sim_place(Sim* sim, std::uint32_t x, std::uint32_t y) { sim->place(x, y); }
EMSCRIPTEN_KEEPALIVE std::uint64_t sim_hash(const Sim* sim) { return sim->hash(); }
EMSCRIPTEN_KEEPALIVE const std::uint8_t* sim_tiles(const Sim* sim) { return sim->tiles().data(); }
EMSCRIPTEN_KEEPALIVE std::uint32_t sim_size() { return Sim::size; }
}
