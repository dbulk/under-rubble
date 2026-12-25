#include "items.hpp"

#include <algorithm>

namespace core {

std::uint32_t Inventory::total() const {
  std::uint32_t sum = 0;
  for (const auto& stack : used) sum += stack.count;
  return sum;
}

std::uint32_t Inventory::count(Tile what) const {
  std::uint32_t sum = 0;
  for (const auto& stack : used) sum += stack.what == what ? stack.count : 0;
  return sum;
}

bool Inventory::hasRoom(Tile what) const {
  return used.size() < slots ||
         std::ranges::any_of(
             used, [what](const Stack& stack) { return stack.what == what && stack.count < mostInSlot; });
}

bool Inventory::has(Tile what) const { return std::ranges::contains(used, what, &Stack::what); }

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

void Inventory::remove(Tile what, std::uint32_t count) {
  // From the last slot with any, as the ones before it are full
  for (auto slot = used.end(); count > 0 && slot != used.begin();) {
    --slot;
    if (slot->what != what) continue;
    const auto taken = std::min(count, slot->count);
    slot->count -= taken;
    count -= taken;
    if (slot->count == 0) slot = used.erase(slot);
  }
}

std::uint64_t Hoard::total() const {
  std::uint64_t sum = 0;
  for (const auto count : counts) sum += count;
  return sum;
}

void Hoard::giveTo(Inventory& to, Tile what, std::uint32_t most) {
  auto& here = counts.at(static_cast<std::size_t>(what));
  const auto taken = static_cast<std::uint32_t>(std::min<std::uint64_t>(most, here));
  here -= taken - to.add(what, taken);
}

void Hoard::takeAll(Inventory& from) {
  for (const auto& stack : from.stacks()) add(stack.what, stack.count);
  from.clear();
}

}
