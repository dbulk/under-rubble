// The simulation with no graphics. Prints a line for test/replays.txt.
#include "world.hpp"

#include <array>
#include <charconv>
#include <cstdint>
#include <print>
#include <string_view>

namespace {

template <typename Number> bool read(std::string_view text, Number& value) {
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  return error == std::errc{} && end == text.data() + text.size();
}

}

int main(int count, char** args) {
  std::uint64_t seed = 0;
  std::array<std::int32_t, 4> area{}; // the first chunk's x and y, then how many across and down
  bool good = count == 7 && std::string_view(args[1]) == "land" && read(args[2], seed);
  for (std::size_t i = 0; good && i < area.size(); ++i) good = read(args[3 + i], area.at(i));
  const auto [x, y, wide, tall] = area;
  if (!good || wide < 1 || tall < 1) {
    std::println(stderr, "usage: lab land <seed> <x> <y> <wide> <tall>, all but the seed in chunks");
    return 2;
  }
  core::World world(seed);
  std::println("land {} {} {} {} {} {:016x}", seed, x, y, wide, tall, world.landHash({x, y}, wide, tall));
}
