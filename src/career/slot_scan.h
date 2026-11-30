#pragma once
// What the saved careers' slots hold, as the boot and the menus ask it: whether any slot holds a save, which saved career a run continues, and loading it.
//
// Continuing (owner, playtest 6; Kamata's, not the game's: the game boots with no career in memory and puts the main menu on Load when the card holds files, `0x24C838`): Kamata loads one at boot instead,
// so the main menu starts on Continue and Continue goes on with that career. It is the first slot that holds a career (`Used`); a slot the store cannot read is passed over, and when no slot holds one
// nothing is loaded, the cursor stays on Load and the load screen offers the repair. (`--save <file>` loads slot 0 of that file: a developer's preset, not this.)
#include <cstddef>
#include <optional>
#include <string>

#include "career/record.h"
#include "career/save_store.h"

namespace kamata::career {

// Whether the card holds a save: any slot not empty (a slot the store cannot read counts, as the load screen's listing counts it).
inline bool holdsAnySave(const SaveStore& store) {
  for (std::size_t slot = 0; slot < kSlotCount; ++slot)
    if (store.state(slot) != SlotState::Empty) return true;
  return false;
}

// The first slot that holds a career; none when no slot does.
inline std::optional<std::size_t> continueSlot(const SaveStore& store) {
  for (std::size_t slot = 0; slot < kSlotCount; ++slot)
    if (store.state(slot) == SlotState::Used) return slot;
  return std::nullopt;
}

struct ContinuedCareer {
  std::size_t slot = 0;
  Record record{};
};

// The career a run continues, loaded: none when no slot holds one, or when the slot that does fails to load (`problem` says which entry and why, for the log).
struct CareerToContinue {
  std::optional<ContinuedCareer> career;
  std::string problem;
};

inline CareerToContinue careerToContinue(SaveStore& store) {
  const std::optional<std::size_t> slot = continueSlot(store);
  if (!slot) return {};
  auto loaded = store.load(*slot);
  if (!loaded.ok()) return {std::nullopt, "entry " + std::to_string(*slot + 1) + ": " + loaded.error};
  return {ContinuedCareer{*slot, loaded.value}, {}};
}

}  // namespace kamata::career
