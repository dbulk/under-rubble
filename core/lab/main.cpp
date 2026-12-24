// The simulation with no graphics. Prints a line for test/replays.txt, or how long the ticks took.
#include "bench.hpp"
#include "replay.hpp"

#include <print>
#include <span>
#include <string_view>
#include <vector>

int main(int count, char** args) {
  const std::vector<std::string_view> words(args + 1, args + count);
  if (!words.empty() && words[0] == "bench") {
    if (const auto result = bench::time(words)) {
      bench::print(*result);
      return 0;
    }
  }
  const auto hash = replay::play(words);
  if (!hash) {
    std::println(stderr, "usage: lab land <seed> <x> <y> <wide> <tall>, in chunks\n"
                         "       lab run <seed> <ticks> [<tick>:<person>:<walk, dig, stop, join, chest or "
                         "unload>:<x>:<y>]...\n"
                         "         where scatter:<count>:<wide>:<tall> is that many joins, at random places\n"
                         "       lab save, and the same as for run\n"
                         "       lab bench, and the same, with everyone kept busy and the ticks timed\n"
                         "         where collapse:<tick> blocks every tunnel then");
    return 2;
  }
  for (const auto word : words) std::print("{} ", word);
  std::println("{:016x}", *hash);
}
