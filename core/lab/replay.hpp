#pragma once

#include "bytes.hpp"
#include "generate.hpp"
#include "orders.hpp"
#include "random.hpp"
#include "sim.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/**
 * What the lab is asked to do, which is also a line of test/replays.txt with the hash left off:
 *   land <seed> <x> <y> <wide> <tall>, in chunks
 *   run <seed> <ticks> [<tick>:<person>:<kind, from
 * core::orderKinds>:<x>:<y>[:<wide>:<tall>][:<material or role>]]... with a size for a kind that takes one,
 * and x and y at the top left of it, where scatter:<count>:<wide>:<tall> can stand for that many joins on the
 * first tick, at random places save, and the same as for run, for the checksum at the end of a save made then
 */
namespace replay {

template <typename Number> bool read(std::string_view text, Number& value) {
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  return error == std::errc{} && end == text.data() + text.size();
}

inline std::optional<core::Order> readOrder(std::string_view text) {
  std::vector<std::string_view> parts;
  for (const auto part : std::views::split(text, ':')) parts.emplace_back(part);
  core::Order order{};
  if (parts.size() < 5 || !read(parts[0], order.tick) || !read(parts[1], order.person)) return std::nullopt;
  if (!read(parts[3], order.at.x) || !read(parts[4], order.at.y)) return std::nullopt;
  const auto kind = std::ranges::find(core::orderKinds, parts[2], &core::OrderKind::name);
  if (kind == core::orderKinds.end()) return std::nullopt;
  order.kind = kind->kind;
  std::size_t used = 5;
  if (kind->size) {
    used += 2;
    if (parts.size() < used || !read(parts[5], order.size.wide) || !read(parts[6], order.size.tall))
      return std::nullopt;
  }
  if (parts.size() == used) return kind->material || kind->role ? std::nullopt : std::optional(order);
  if (parts.size() > used + 1) return std::nullopt;
  if (kind->role) {
    for (std::uint8_t i = 0; i <= static_cast<std::uint8_t>(lastOf(core::Role{})); ++i) {
      order.role = static_cast<core::Role>(i);
      if (nameOf(order.role) == parts[used]) return order;
    }
    return std::nullopt;
  }
  const auto material = std::ranges::find(core::kinds, parts[used], &core::Kind::name);
  if (material == core::kinds.end()) return std::nullopt;
  order.material = static_cast<core::Tile>(material - core::kinds.begin());
  if (order.material == core::Tile::air) return std::nullopt; // which is none, and so left off
  return order;
}

/** What was typed, with any - replaced by all the words of a file, as a shell can't take very many */
inline std::vector<std::string> gather(std::span<const char* const> args, std::istream& file) {
  std::vector<std::string> words;
  for (const std::string_view arg : args) {
    if (arg != "-") {
      words.emplace_back(arg);
      continue;
    }
    for (std::string word; file >> word;) words.push_back(word);
  }
  return words;
}

/** Somewhere to stand, at random, in so many tiles across the middle and down from the ground */
inline core::Point findStart(core::World& land, std::int32_t who, std::int32_t wide, std::int32_t tall) {
  const auto seed = land.from();
  core::Point ground;
  for (std::uint32_t turn = 0; turn < 64; ++turn) { // in case there's no cave below
    const auto rolled = core::roll(seed, core::Purpose::starts, who, 0, turn);
    const auto x = core::below(rolled, wide) - wide / 2;
    const auto top = core::surface(seed, x) - 1;
    if (turn == 0) ground = {x, top};
    const auto end = std::min(top + tall, core::bottom);
    for (auto y = top + core::below(rolled << 32, tall); y < end; ++y) {
      if (!core::kind(land.front(x, y)).solid && core::stands(land, {x, y})) return {x, y};
    }
  }
  return ground;
}

/** Gives the joins that a scatter stands for. The places are found in a copy of the land, so that finding
 * them makes none of it early. */
inline bool scatter(core::Sim& sim, std::string_view text) {
  std::vector<std::string_view> parts;
  for (const auto part : std::views::split(text, ':')) parts.emplace_back(part);
  std::int32_t count = 0, wide = 0, tall = 0;
  if (parts.size() != 4 || !read(parts[1], count) || !read(parts[2], wide) || !read(parts[3], tall))
    return false;
  if (count < 1 || wide < 1 || wide > core::World::reach || tall < 1 || tall > core::bottom) return false;
  core::World land(sim.land().from());
  for (std::int32_t who = 0; who < count; ++who) {
    if (!sim.order({1, 0, core::Order::Kind::join, findStart(land, who, wide, tall)})) return false;
  }
  return true;
}

/** Everything after the seed and the ticks. Returns whether it all made sense. */
inline bool give(core::Sim& sim, std::span<const std::string_view> words) {
  return std::ranges::all_of(words, [&sim](std::string_view word) {
    if (word.starts_with("scatter:")) return scatter(sim, word);
    const auto order = readOrder(word);
    return order && sim.order(*order);
  });
}

/** The hash it comes to, or nothing if it makes no sense. A run can be saved and loaded again every so many
 * ticks, which should make no difference. */
inline std::optional<std::uint64_t> play(std::span<const std::string_view> words,
                                         std::uint64_t reloadEvery = 0) {
  std::uint64_t seed = 0;
  if (words.size() < 3 || !read(words[1], seed)) return std::nullopt;
  if (words[0] == "land" && words.size() == 6) {
    std::array<std::int32_t, 4> area{};
    for (std::size_t i = 0; i < area.size(); ++i) {
      if (!read(words[2 + i], area.at(i))) return std::nullopt;
    }
    const auto [x, y, wide, tall] = area;
    if (wide < 1 || tall < 1) return std::nullopt;
    return core::World(seed).landHash({x, y}, wide, tall);
  }
  std::uint64_t ticks = 0;
  if ((words[0] != "run" && words[0] != "save") || !read(words[2], ticks)) return std::nullopt;
  core::Sim sim(seed);
  if (!give(sim, words.subspan(3))) return std::nullopt;
  while (sim.now() < ticks) {
    sim.tick();
    if (reloadEvery == 0 || sim.now() % reloadEvery != 0) continue;
    auto loaded = core::Sim::load(sim.save());
    if (!loaded) return std::nullopt;
    sim = std::move(*loaded);
  }
  if (words[0] == "run") return sim.hash();
  const auto save = sim.save();
  return core::Reader(std::span(save).last(sizeof(std::uint64_t))).take<std::uint64_t>();
}

}
