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
  /** How many things are in chests at the end */
  std::uint64_t hauled = 0;
  std::size_t chunks = 0;
  std::uint64_t hash = 0;
};

/**
 * Each has a chest at the start of an old tunnel, which is made for them, and works at the far end of it.
 * They dig a few tiles further, bring them back to the chest, and go again. When it's long enough, or they've
 * fallen out of it, they start another from there, with a chest of its own.
 */
class Work {
public:
  /** Orders more for anyone who has run out, for the next tick */
  void give(core::Sim& sim) {
    for (std::uint32_t number = 1; const auto* person = sim.person(number); ++number) {
      if (number > tunnels.size()) {
        const auto length =
            shortest + static_cast<std::int32_t>(core::mix(number) % (longest - shortest + 1));
        tunnels.push_back(
            {.home = person->at, .way = number % 2 == 0 ? 1 : -1, .length = length, .end = length + further});
        hollow(sim.land(), tunnels.back(), number);
        order(sim, number, core::Order::Kind::chest, person->at);
      }
      // They begin over the first second, so as not to all be in step
      if (sim.now() < number % core::ticksPerSecond) continue;
      if (!person->jobs.empty() || person->doing != core::Person::Doing::nothing) continue;
      dig(sim, number, person->at);
    }
  }

private:
  static constexpr std::int32_t trip = 4; // tiles dug before going back
  // How long the old tunnels are, in tiles
  static constexpr std::int32_t shortest = 16;
  static constexpr std::int32_t longest = 256;
  static constexpr std::int32_t further = 48; // and how much is added before starting another

  struct Tunnel {
    core::Point home;
    std::int32_t way;
    std::int32_t length;
    std::int32_t end;
  };
  std::vector<Tunnel> tunnels;

  static void order(core::Sim& sim, std::uint32_t number, core::Order::Kind kind, core::Point at) {
    sim.order({sim.now() + 1, number, kind, at});
  }

  /** With a floor all along it, as it may cross caves */
  static void hollow(core::World& land, const Tunnel& tunnel, std::uint32_t number) {
    for (std::int32_t i = 1; i <= tunnel.length; ++i) {
      const auto x = tunnel.home.x + tunnel.way * i;
      land.set(x, tunnel.home.y, core::Tile::air, number);
      if (!core::stands(land, {x, tunnel.home.y})) land.set(x, tunnel.home.y + 1, core::Tile::earth, number);
    }
  }

  void dig(core::Sim& sim, std::uint32_t number, core::Point at) {
    auto& tunnel = tunnels[number - 1];
    if (tunnel.length >= tunnel.end || at.y != tunnel.home.y) {
      const auto way = at == tunnel.home ? -tunnel.way : tunnel.way; // they got nowhere that way
      tunnel = {.home = at, .way = way, .length = 0, .end = further};
      order(sim, number, core::Order::Kind::chest, at);
    }
    for (std::int32_t i = 0; i < trip; ++i) {
      ++tunnel.length;
      order(sim, number, core::Order::Kind::dig, {tunnel.home.x + tunnel.way * tunnel.length, tunnel.home.y});
    }
    if (tunnel.length < tunnel.end) order(sim, number, core::Order::Kind::unload, tunnel.home);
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
  for (const auto& [at, held] : sim.allChests()) result.hauled += held.total();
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
  std::println("hauled   {} tiles", result.hauled);
  std::println("chunks   {}", result.chunks);
  std::println("hash     {:016x}", result.hash);
}

}
