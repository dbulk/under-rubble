#pragma once

#include <cstddef>
#include <cstdint>

namespace core {

/** FNV-1a, over whole numbers from the lowest byte up, so that it's the same on every machine */
class Hash {
public:
  template <typename Number> void add(Number value) {
    auto left = static_cast<std::uint64_t>(value);
    for (std::size_t i = 0; i < sizeof(Number); ++i) {
      result = (result ^ (left & 0xFF)) * 0x100000001B3;
      left >>= 8;
    }
  }
  [[nodiscard]] std::uint64_t value() const { return result; }

private:
  std::uint64_t result = 0xCBF29CE484222325;
};

}
