#pragma once
// The game's save file as data (docs/formats/SAVE.md sections 2 and 3): three entry slots, each a Record or empty, and the few bytes of the
// file outside the slots. The checksum is not a member: the codec checks it on decode and makes it on encode.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "career/record.h"

namespace kamata::career {

inline constexpr std::size_t kFileSize = 0x69E0;  // 27,104

// A slot is empty when its first byte is zero. The game's new-card path clears only that byte, so an empty slot may hold what the card held
// before; those bytes are kept in `residue` (first byte zero) or the slot's round trip would lose them. Used: `record` (name_long[0] not zero).
// Both set is invalid, and so is a residue whose first byte is not zero: `encode` refuses them.
struct Slot {
  std::optional<Record> record;
  std::optional<std::array<std::uint8_t, kSlotSize>> residue;  // an empty slot's non-zero bytes; absent when the slot is all zero

  bool operator==(const Slot&) const = default;
};

struct SaveFile {
  std::array<Slot, kSlotCount> slots{};
  std::array<std::uint8_t, 8> header_spare{};   // file 0x08: no code writes it, kept
  std::uint8_t icon_set_flag = 0;               // file 0x69D0: 1 once the icon set of a finished career (gp_progress >= 5) was written, 0 again after a save below class 5 (career/icon_set.h)
  std::array<std::uint8_t, 15> tail_spare{};    // file 0x69D1: no code writes it, kept

  bool operator==(const SaveFile&) const = default;
};

}  // namespace kamata::career
