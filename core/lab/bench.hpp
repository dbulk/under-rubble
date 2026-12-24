#pragma once

#include "replay.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <optional>
#include <print>
#include <span>
#include <string_view>
#include <vector>

/** Times the ticks of a run in which everyone is kept busy */
namespace bench {

struct Result {
  std::uint32_t miners = 0;
  /** What each tick took, from the first */
  std::vector<double> milliseconds;
  /** How much of the time people were doing something, from 0 to 1 */
  double busy = 0;
  std::size_t chunks = 0;
  std::uint64_t hash = 0;
};

/**
 * Stands in for hauling, until there is any: each digs a tunnel along from where they are, and walks back to
 * its start after every few tiles. When it's long enough, or they've fallen out of it, they start another.
 */
class Work {
public:
  /** Orders more for anyone who has run out, for the next tick */
  void give(core::Sim& sim) {
    for (std::uint32_t number = 1; const auto* person = sim.person(number); ++number) {
      if (number > tunnels.size()) tunnels.push_back({.home = person->at, .way = number % 2 == 0 ? 1 : -1});
      // They begin over the first second, so as not to all be in step
      if (sim.now() < number % core::ticksPerSecond) continue;
      if (!person->jobs.empty() || person->doing != core::Person::Doing::nothing) continue;
      dig(sim, number, person->at);
    }
  }

private:
  static constexpr std::int32_t trip = 4;     // tiles dug before walking back
  static constexpr std::int32_t longest = 48; // tiles

  struct Tunnel {
    core::Point home;
    std::int32_t way;
    std::int32_t length = 0;
  };
  std::vector<Tunnel> tunnels;

  void dig(core::Sim& sim, std::uint32_t number, core::Point at) {
    auto& tunnel = tunnels[number - 1];
    if (tunnel.length >= longest) tunnel = {.home = at, .way = -tunnel.way};
    if (at != tunnel.home) tunnel = {.home = at, .way = tunnel.way};
    const auto order = [&](core::Order::Kind kind, core::Point where) {
      sim.order({sim.now() + 1, number, kind, where});
    };
    for (std::int32_t i = 0; i < trip; ++i) {
      ++tunnel.length;
      order(core::Order::Kind::dig, {tunnel.home.x + tunnel.way * tunnel.length, tunnel.home.y});
    }
    if (tunnel.length < longest) order(core::Order::Kind::walk, tunnel.home);
  }
};

/** Takes the same words as a run. Only the ticks are timed, which includes making the land they reach. */
inline std::optional<Result> time(std::span<const std::string_view> words) {
  std::uint64_t seed = 0, ticks = 0;
  if (words.size() < 3 || !replay::read(words[1], seed) || !replay::read(words[2], ticks) || ticks < 2)
    return std::nullopt;
  core::Sim sim(seed);
  if (!replay::give(sim, words.subspan(3))) return std::nullopt;
  Work work;
  Result result;
  std::uint64_t present = 0, busy = 0;
  while (sim.now() < ticks) {
    work.give(sim);
    const auto start = std::chrono::steady_clock::now();
    sim.tick();
    const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - start;
    result.milliseconds.push_back(took.count());
    result.miners = 0;
    while (const auto* person = sim.person(result.miners + 1)) {
      ++result.miners;
      if (person->doing != core::Person::Doing::nothing) ++busy;
    }
    present += result.miners;
  }
  result.busy = static_cast<double>(busy) / static_cast<double>(present);
  result.chunks = sim.land().held();
  result.hash = sim.hash();
  return result;
}

inline void print(const Result& result) {
  // Everyone who's there from the start arrives in the first tick, and the land around them is made
  const auto each = std::span(result.milliseconds).subspan(1);
  const auto average = std::accumulate(each.begin(), each.end(), 0.0) / static_cast<double>(each.size());
  const auto worst = std::ranges::max_element(each);
  std::vector<double> sorted(each.begin(), each.end());
  std::ranges::sort(sorted);
  std::println("miners   {}, busy {:.0f}% of the time", result.miners, result.busy * 100);
  std::println("first    {:.3f} ms, as they arrive, and not counted below", result.milliseconds.front());
  std::println("average  {:.3f} ms a tick, over {}", average, each.size());
  std::println("99%      {:.3f} ms or less", sorted[(sorted.size() - 1) * 99 / 100]);
  std::println("worst    {:.3f} ms, at tick {}", *worst, worst - each.begin() + 2);
  std::println("chunks   {}", result.chunks);
  std::println("hash     {:016x}", result.hash);
}

}
