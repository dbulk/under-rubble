#include "items.hpp"

#include <algorithm>
#include <utility>

namespace core {

std::uint32_t Inventory::emptySlots() const {
  return slots - static_cast<std::uint32_t>(used.size()) - (held == Tool::hands ? 0 : 1);
}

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
  return emptySlots() > 0 || std::ranges::any_of(used, [what](const Stack& stack) {
           return stack.what == what && stack.count < mostInSlot;
         });
}

bool Inventory::has(Tile what) const { return std::ranges::contains(used, what, &Stack::what); }

std::uint32_t Inventory::add(Tile what, std::uint32_t count) {
  for (auto& stack : used) {
    if (stack.what != what || stack.count >= mostInSlot) continue;
    const auto fits = std::min(count, mostInSlot - stack.count);
    stack.count += fits;
    count -= fits;
  }
  while (count > 0 && emptySlots() > 0) {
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

Tool Inventory::best(bool bench) const {
  return bestTool([this](Tile what) { return count(what); }, bench);
}

bool Inventory::make(const Recipe& recipe) {
  auto after = *this;
  for (const auto& [what, needs] : recipe.from) {
    if (count(what) < needs) return false;
    after.remove(what, needs);
  }
  if (after.add(recipe.makes, recipe.count) > 0) return false;
  *this = std::move(after);
  return true;
}

bool Inventory::make(bool bench) {
  const auto tool = best(bench);
  if (held != Tool::hands || tool == Tool::hands) return false;
  auto after = *this;
  after.remove(Tile::trunk, woodInTool);
  after.remove(kind(tool).head, headInTool);
  if (after.emptySlots() == 0) return false;
  after.held = tool;
  after.left = kind(tool).uses;
  *this = std::move(after);
  return true;
}

void Inventory::wear() {
  if (left == 0) return;
  --left;
  if (left == 0) held = Tool::hands;
}

std::uint64_t Hoard::total() const {
  std::uint64_t sum = 0;
  for (const auto count : counts) sum += count;
  return sum;
}

void Hoard::remove(Tile what, std::uint64_t count) {
  auto& here = counts.at(static_cast<std::size_t>(what));
  here -= std::min(count, here);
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
