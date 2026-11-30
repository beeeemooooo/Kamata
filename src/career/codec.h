#pragma once
// The codec between the game's 27,104-byte save and `SaveFile` (docs/formats/SAVE.md sections 2 to 4). No coding, no compression: the file is
// the game's buffer, so `encode(decode(x)) == x` for every file `decode` accepts. Bad input is an error value, never an exception.
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "career/save_file.h"
#include "core/outcome.h"

namespace kamata::career {

// One slot's bytes and its record: the same walk `decode` and `encode` use, for a file of Kamata's own that keeps a slot's layout.
// `decode_record` reads exactly kSlotSize bytes (the caller checks the size); it does not look at the first byte's meaning.
std::array<std::uint8_t, kSlotSize> encode_record(const Record& record);
Record decode_record(std::span<const std::uint8_t> slot_bytes);

// The game's check (SAVE.md 3): the byte sum of file bytes 0x10..0x69DF; expects a whole file (kFileSize bytes). The game adds 8 more bytes past the buffer; they are zero, so they add nothing.
std::uint64_t checksum(std::span<const std::uint8_t> file);

// Refuses a size other than kFileSize and a stored sum that differs from the file's, as the game does. An all-zero file is three empty slots.
core::Outcome<SaveFile> decode(std::span<const std::uint8_t> bytes);

// Always kFileSize bytes with the checksum made; it writes what it is given, so an all-zero SaveFile gives the game's all-zero file (whether to write
// one is the caller's policy: Kamata writes a file only for a career). Fails when a used slot's first name byte is zero (it would read back as empty),
// a used slot also has residue, or an empty slot's residue starts with a non-zero byte. The errors name the slot.
core::Outcome<std::vector<std::uint8_t>> encode(const SaveFile& file);

}  // namespace kamata::career
