#include "items.hpp"

#include <algorithm>

namespace core {

std::uint32_t Inventory::total() const {
  std::uint32_t sum = 0;
  for (const auto& stack : used) sum += stack.count;
  return sum;
}

bool Inventory::hasRoom(Tile what) const {
  return used.size() < slots ||
         std::ranges::any_of(
             used, [what](const Stack& stack) { return stack.what == what && stack.count < mostInSlot; });
}

std::uint32_t Inventory::add(Tile what, std::uint32_t count) {
  for (auto& stack : used) {
    if (stack.what != what || stack.count >= mostInSlot) continue;
    const auto fits = std::min(count, mostInSlot - stack.count);
    stack.count += fits;
    count -= fits;
  }
  while (count > 0 && used.size() < slots) {
    const auto fits = std::min(count, mostInSlot);
    used.push_back({what, fits});
    count -= fits;
  }
  return count;
}

void Inventory::moveTo(Inventory& other) {
  for (auto& stack : used) stack.count = other.add(stack.what, stack.count);
  std::erase_if(used, [](const Stack& stack) { return stack.count == 0; });
}

}
