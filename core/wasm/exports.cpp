// What TypeScript can call. src/core.ts has the other side.
#include "world.hpp"

#include <emscripten/emscripten.h>

#include <vector>

namespace {

struct Handle {
  core::World world;
  std::vector<core::Tile> seen; // what world_look last gave
};

}

extern "C" {

EMSCRIPTEN_KEEPALIVE Handle* world_new(std::uint64_t seed) { return new Handle{core::World(seed), {}}; }
EMSCRIPTEN_KEEPALIVE void world_free(Handle* handle) { delete handle; }
EMSCRIPTEN_KEEPALIVE void world_set(Handle* handle, std::int32_t x, std::int32_t y, core::Tile tile,
                                    std::uint32_t who) {
  handle->world.set(x, y, tile, who);
}
EMSCRIPTEN_KEEPALIVE std::uint64_t world_hash(const Handle* handle) { return handle->world.hash(); }
EMSCRIPTEN_KEEPALIVE std::uint64_t world_land_hash(Handle* handle, std::int32_t x, std::int32_t y,
                                                   std::int32_t wide, std::int32_t tall) {
  return handle->world.landHash({x, y}, wide, tall);
}
/** One chunk's fronts, then its walls behind */
EMSCRIPTEN_KEEPALIVE const core::Tile* world_look(Handle* handle, std::int32_t x, std::int32_t y) {
  const auto& chunk = handle->world.chunk({x, y});
  handle->seen.resize(2 * core::chunkTiles);
  for (std::size_t at = 0; at < core::chunkTiles; ++at) {
    handle->seen[at] = chunk.front.get(at);
    handle->seen[core::chunkTiles + at] = chunk.back.get(at);
  }
  return handle->seen.data();
}
}
