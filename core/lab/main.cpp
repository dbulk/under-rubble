// The simulation with no graphics. Prints a line for test/replays.txt.
#include "sim.hpp"

#include <charconv>
#include <cstdint>
#include <optional>
#include <print>
#include <string_view>

namespace {

std::optional<std::uint64_t> number(std::string_view text) {
  std::uint64_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
  return value;
}

}

int main(int count, char** args) {
  const auto seed = count == 3 ? number(args[1]) : std::nullopt;
  const auto ticks = count == 3 ? number(args[2]) : std::nullopt;
  if (!seed || !ticks) {
    std::println(stderr, "usage: lab <seed> <ticks>");
    return 2;
  }
  core::Sim sim(*seed);
  for (std::uint64_t i = 0; i < *ticks; ++i) sim.tick();
  std::println("{} {} {:016x}", *seed, *ticks, sim.hash());
}
