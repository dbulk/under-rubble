// The simulation with no graphics. Prints a line for test/replays.txt, how long the ticks took, or what
// people did.
#include "bench.hpp"
#include "replay.hpp"
#include "report.hpp"

#include <iostream>
#include <print>
#include <span>
#include <string_view>
#include <vector>

int main(int count, char** args) {
  const std::span<const char* const> asked(args + 1, args + count);
  const auto gathered = replay::gather(asked, std::cin);
  const std::vector<std::string_view> words(gathered.begin(), gathered.end());
  if (!words.empty() && words[0] == "bench") {
    if (const auto result = bench::time(words)) {
      bench::print(*result);
      return 0;
    }
  }
  if (!words.empty() && words[0] == "report") {
    if (const auto result = report::make(words)) {
      report::print(*result);
      return 0;
    }
  }
  const auto hash = replay::play(words);
  if (!hash) {
    std::println(
        stderr,
        "usage: lab land <seed> <x> <y> <wide> <tall>, in chunks\n"
        "       lab run <seed> <ticks> [<tick>:<person>:<kind>:<x>:<y>[:<wide>:<tall>][:<material>]]...\n"
        "         where scatter:<count>:<wide>:<tall> is that many joins, at random places\n"
        "         and - is all the orders in < <file>, one to a line\n"
        "       lab save, and the same as for run\n"
        "       lab bench, and the same, with everyone kept busy and the ticks timed\n"
        "         where collapse:<tick> blocks every tunnel then\n"
        "       lab report, and the same as for run, for what people did with their time");
    std::print(stderr, "kinds of order:");
    for (const auto& kind : core::orderKinds) std::print(stderr, " {}", kind.name);
    std::println(stderr, "");
    return 2;
  }
  for (const std::string_view word : asked) std::print("{} ", word);
  std::println("{:016x}", *hash);
}
