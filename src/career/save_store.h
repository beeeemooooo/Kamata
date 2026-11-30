#pragma once
// Contract K1 (docs/K8_PLAN.md 3.2, decision 8): what a screen asks of the player's saved careers. No memory card and no files here: the
// game's card calls become these three questions, answered as values. The game's own waits are the screens' counters, not the store's.
// `host` implements it (K8 C1b); tests use `RecordingSaveStore` (career/recording_save_store.h). After the contract freeze it changes only by adding.
#include <cstddef>

#include "career/record.h"
#include "core/outcome.h"
#include "core/status.h"

namespace kamata::career {

// What a slot holds, as the card screens need it: nothing, a career, or something the store could not read (the game's "data error" branch).
enum class SlotState { Empty, Used, Unreadable };

class SaveStore {
 public:
  virtual ~SaveStore() = default;

  // The slot (0 to kSlotCount - 1). A store with no save at all answers Empty for every slot; a slot out of range answers Empty.
  virtual SlotState state(std::size_t slot) const = 0;
  // The career in the slot; an error when the slot is not Used (the message says which case: empty, out of range, unreadable).
  virtual core::Outcome<Record> load(std::size_t slot) = 0;
  // Replaces the slot's career; the result says whether it is durable. A record whose name_long[0] is zero is refused (it would read back as
  // an empty slot), as is a slot out of range.
  virtual core::Status save(std::size_t slot, const Record& record) = 0;

  // The data file's icon flag (file 0x69D0, SAVE.md 6) as the store holds it: the slot save compares it with the career's `gp_progress` (`icon_set.h`) to decide whether the folder's icon files are rewritten.
  // Additive (K8 gate close): a store that keeps no flag answers 0, the first set. A store that persists a flag overrides this and moves it in `save` by `iconFlagAfterSave`.
  virtual std::uint8_t iconSetFlag() const { return 0; }
};

}  // namespace kamata::career
