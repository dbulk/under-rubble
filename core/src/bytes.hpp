#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace core {

/** Whole numbers as bytes, from the lowest up, so that they're the same on every machine */
class Writer {
public:
  template <typename Number> void add(Number value) {
    auto left = static_cast<std::uint64_t>(value);
    for (std::size_t i = 0; i < sizeof(Number); ++i) {
      bytes.push_back(static_cast<std::uint8_t>(left & 0xFF));
      left >>= 8;
    }
  }

  std::vector<std::uint8_t> bytes;
};

/** Reads them back. Once anything is wrong it stays wrong, and gives only zeros. */
class Reader {
public:
  explicit Reader(std::span<const std::uint8_t> bytes) : left(bytes) {}

  template <typename Number> Number take() {
    if (left.size() < sizeof(Number)) refuse();
    if (!fine) return Number{};
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < sizeof(Number); ++i) value |= std::uint64_t{left[i]} << (8 * i);
    left = left.subspan(sizeof(Number));
    return static_cast<Number>(value);
  }

  /** The same, for something that can't be more than `last` */
  template <typename Number> Number take(Number last) {
    const auto value = take<Number>();
    if (value <= last) return value;
    refuse();
    return Number{};
  }

  void refuse() { fine = false; }
  [[nodiscard]] bool good() const { return fine; }
  [[nodiscard]] bool finished() const { return left.empty(); }

private:
  std::span<const std::uint8_t> left;
  bool fine = true;
};

}
