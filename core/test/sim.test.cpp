#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "sim.hpp"

#include <fstream>

TEST_CASE("replays come out as recorded") {
  std::ifstream file(REPLAYS);
  std::uint64_t seed = 0, ticks = 0, hash = 0;
  int replays = 0;
  while (file >> std::dec >> seed >> ticks >> std::hex >> hash) {
    CAPTURE(seed);
    CAPTURE(ticks);
    core::Sim sim(seed);
    for (std::uint64_t i = 0; i < ticks; ++i) sim.tick();
    CHECK(sim.hash() == hash);
    ++replays;
  }
  CHECK(file.eof());
  CHECK(replays > 0);
}

TEST_CASE("an order changes the outcome, and one off the edge doesn't") {
  core::Sim left(1), ordered(1), refused(1);
  ordered.place(3, 4);
  refused.place(core::Sim::size, 0);
  CHECK(ordered.hash() != left.hash());
  CHECK(refused.hash() == left.hash());
}
