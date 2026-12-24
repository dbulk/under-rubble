// The simulation with no graphics. Prints a line for test/replays.txt.
#include "replay.hpp"

#include <print>
#include <span>
#include <string_view>
#include <vector>

int main(int count, char** args) {
  const std::vector<std::string_view> words(args + 1, args + count);
  const auto hash = replay::play(words);
  if (!hash) {
    std::println(stderr, "usage: lab land <seed> <x> <y> <wide> <tall>, in chunks\n"
                         "       lab run <seed> <ticks> [<tick>:<person>:<walk, dig or stop>:<x>:<y>]...\n"
                         "       lab save, and the same as for run");
    return 2;
  }
  for (const auto word : words) std::print("{} ", word);
  std::println("{:016x}", *hash);
}
