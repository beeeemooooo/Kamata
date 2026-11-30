#pragma once
// Kamata's own save file for the careers (K8 plan decision 7) and the way to and from the game's 27,104-byte file (docs/formats/SAVE.md).
// The file is versioned and checksummed; it holds three optional entries, each a slot's record in the slot layout of `career::encode_record`.
// Pure bytes, no file access: `host/file_save_store` and `host/card_export` read and write them.
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "career/record.h"
#include "core/outcome.h"

namespace kamata::host {

inline constexpr std::uint32_t kCareerFileVersion = 1;

// The player's careers: the three entry slots, each a record or empty.
struct Careers {
  std::array<std::optional<career::Record>, career::kSlotCount> slots{};
  std::uint8_t icon_set_flag = 0;  // the game's icon flag (SAVE.md 6): moved by a save when the icon set changes (career/icon_set.h), kept by an import, written as it is by an export

  bool operator==(const Careers&) const = default;
};

// Kamata's file. Layout (little-endian): "KCAR", u32 version, u64 FNV-1a of everything after it, u8 slot count, u8 icon flag, then per slot a u8 present flag and,
// when present, career::kSlotSize bytes. `decode` refuses a wrong magic, a version it does not know, a wrong sum, a wrong slot count and a wrong length.
std::vector<std::uint8_t> encodeCareerFile(const Careers& careers);
core::Outcome<Careers> decodeCareerFile(const std::vector<std::uint8_t>& bytes);

// Import: the game's file as careers. The game's residue in empty slots and its spare bytes are not kept; its icon flag is. Refuses what
// `career::decode` refuses.
core::Outcome<Careers> importGameSave(const std::vector<std::uint8_t>& gameFile);

// Export: the game's file for the careers, checksum made, the icon flag written as `careers` holds it (a save sets it as the game does, SAVE.md 6). Fails when no
// slot is used: the game's all-zero file is not written (SAVE.md 7, Kamata writes a file only for a career).
core::Outcome<std::vector<std::uint8_t>> exportGameSave(const Careers& careers);

}  // namespace kamata::host
