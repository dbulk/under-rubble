#pragma once

#include "bytes.hpp"
#include "sim.hpp"

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

/**
 * What the lab is asked to do, which is also a line of test/replays.txt with the hash left off:
 *   land <seed> <x> <y> <wide> <tall>, in chunks
 *   run <seed> <ticks> [<tick>:<person>:<walk, dig or stop>:<x>:<y>]...
 *   save, and the same as for run, for the checksum at the end of a save made then
 */
namespace replay {

template <typename Number> bool read(std::string_view text, Number& value) {
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  return error == std::errc{} && end == text.data() + text.size();
}

inline std::optional<core::Order> readOrder(std::string_view text) {
  std::vector<std::string_view> parts;
  for (const auto part : std::views::split(text, ':')) parts.emplace_back(part);
  constexpr std::array<std::string_view, 3> names{"walk", "dig", "stop"};
  core::Order order{};
  if (parts.size() != 5 || !read(parts[0], order.tick) || !read(parts[1], order.person)) return std::nullopt;
  if (!read(parts[3], order.at.x) || !read(parts[4], order.at.y)) return std::nullopt;
  for (std::size_t i = 0; i < names.size(); ++i) {
    if (parts[2] != names.at(i)) continue;
    order.kind = static_cast<core::Order::Kind>(i);
    return order;
  }
  return std::nullopt;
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
  for (const auto word : words.subspan(3)) {
    const auto order = readOrder(word);
    if (!order || !sim.order(*order)) return std::nullopt;
  }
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
