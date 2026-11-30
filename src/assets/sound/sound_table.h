#pragma once
// The table of sounds of a bank (docs/formats/SOUND_BANK.md 5): the section that follows a bank's header in the entry after the bank, which the game reads with the header to
// make its sound groups. The first number says from which sound number the bank's tones are numbered, and each record says, for the tone at its place in the bank's order, two
// things the tone itself does not hold. The fields the game's code does not use are skipped.
#include <cstdint>
#include <span>
#include <vector>

#include "assets/sound/sound_bank.h"
#include "core/outcome.h"

namespace kamata::assets {

struct SoundRecord {
  std::uint16_t attributes = 0;  // the halfword at the record's start, which the game stores in the sound's group and no function of the update tree reads (0 in 1,250 of the disc's 1,268 records, else 240, 320 or 480)
  std::uint8_t kind = 0;         // which voices may play the sound: 0 any, 1 the first half, 2 the last half (docs/behaviour/fields-sound.md 8); on the disc 1 in 1,073 records, 2 in 192, 0 in 3
  std::uint8_t pitchSpread = 0;  // how far the sound's pitch is moved at random when it starts (fields-sound.md 9); 0 in 1,247 records, 20 in 17, 30 in 3 and 40 in 1

  bool operator==(const SoundRecord&) const = default;
};

struct SoundTable {
  std::uint32_t firstSound = 0;          // the sound number of the bank's first tone: the tone that is the n-th of the bank is sound `firstSound + n`
  std::vector<SoundRecord> records;      // for the first tones of the bank; a tone past them has none

  bool operator==(const SoundTable&) const = default;
};

// Reads a table of sounds: a number, a count, then that many records of 12 bytes. Fails for a section shorter than its count says. Bytes after the records are not read.
core::Outcome<SoundTable> parseSoundTable(std::span<const std::uint8_t> section);

// A bank's header and its table of sounds, from the entry the game loads for them (the entry after the bank's own: a pack of two or three sections, the header first and the
// table second; a third section, when there is one, is not read here).
struct SoundBankTable {
  SoundBankHeader header;
  SoundTable table;
};

core::Outcome<SoundBankTable> readSoundBankTable(std::span<const std::uint8_t> pack);

}  // namespace kamata::assets
