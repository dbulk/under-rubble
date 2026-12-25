#pragma once

#include "bytes.hpp"
#include "chunk.hpp"
#include "hash.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <map>
#include <type_traits>
#include <utility>
#include <vector>

// Whatever is saved lists its fields once, in a function called fields() beside them, which passes them all
// to whatever it's given. Put is given to it to save or hash them, and Take to load them, so they always
// agree. A field that only matters sometimes is left out by all of them, going by the ones before it.

namespace core {

/** Adds things to a Hash or a Writer, with everything in them */
template <typename To> class Put {
public:
  explicit Put(To& where) : to(where) {}

  template <typename... Things> void operator()(const Things&... things) { (put(things), ...); }

private:
  To& to;

  template <typename Thing> void put(const Thing& thing) {
    if constexpr (std::is_integral_v<Thing> || std::is_enum_v<Thing>) {
      to.add(thing);
    } else {
      thing.fields(*this);
    }
  }
  template <typename Value> void put(const Layer<Value>& layer) { layer.addTo(to); }
  template <typename Value, std::size_t Count> void put(const std::array<Value, Count>& values) {
    for (const auto& value : values) put(value);
  }
  template <typename Value> void put(const std::vector<Value>& values) { putList(values); }
  template <typename Value> void put(const std::deque<Value>& values) { putList(values); }
  /** By the tick each is for, which is one of its own fields too */
  template <typename Value> void put(const std::multimap<std::uint64_t, Value>& values) {
    putCount(values.size());
    for (const auto& [tick, value] : values) put(value);
  }

  template <typename List> void putList(const List& list) {
    putCount(list.size());
    for (const auto& value : list) put(value);
  }
  void putCount(std::size_t count) { to.add(static_cast<std::uint32_t>(count)); }
};

/** Takes them back from a Reader, in place of what's in them. It refuses a number that isn't one of an
 * enum's, by its lastOf(), and nothing else, so what comes back may still make no sense. */
class Take {
public:
  explicit Take(Reader& where) : from(where) {}

  template <typename... Things> void operator()(Things&... things) { (take(things), ...); }

private:
  Reader& from;

  template <typename Thing> void take(Thing& thing) {
    if constexpr (std::is_same_v<Thing, bool>) {
      thing = from.take(std::uint8_t{1}) != 0;
    } else if constexpr (std::is_integral_v<Thing> || std::is_enum_v<Thing>) {
      thing = from.take(most<Thing>());
    } else {
      thing.fields(*this);
    }
  }
  template <typename Value> void take(Layer<Value>& layer) {
    layer = Layer<Value>::takeFrom(from, most<Value>());
  }
  template <typename Value, std::size_t Count> void take(std::array<Value, Count>& values) {
    for (auto& value : values) take(value);
  }
  template <typename Value> void take(std::vector<Value>& values) { takeList(values); }
  template <typename Value> void take(std::deque<Value>& values) { takeList(values); }
  template <typename Value> void take(std::multimap<std::uint64_t, Value>& values) {
    values.clear();
    takeEach<Value>([&values](Value value) { values.emplace(value.tick, std::move(value)); });
  }

  template <typename List> void takeList(List& list) {
    list.clear();
    takeEach<typename List::value_type>([&list](auto value) { list.push_back(std::move(value)); });
  }
  template <typename Value, typename Keep> void takeEach(const Keep& keep) {
    const auto count = from.take<std::uint32_t>();
    for (std::uint32_t i = 0; i < count && from.good(); ++i) {
      Value value{};
      take(value);
      keep(std::move(value));
    }
  }

  template <typename Number> static constexpr Number most() {
    if constexpr (std::is_enum_v<Number>) {
      return lastOf(Number{});
    } else {
      return std::numeric_limits<Number>::max();
    }
  }
};

}
