#pragma once
// The survey of the disc's sound banks (docs/formats/SOUND_BANK.md 6): every bank entry of the release read from the archive, its header parsed and its samples decoded,
// and what the format pages state counted over all of them. The counts are what the disc test asserts.
#include <cstdint>
#include <string>
#include <vector>

#include "assets/r5_archive.h"
#include "assets/release.h"

namespace kamata::assets {

struct SoundSurvey {
  std::uint32_t entries = 0;            // the bank entries the release names
  std::uint32_t parsed = 0;             // entries read with nothing wrong
  std::uint32_t withSamples = 0;        // entries of two sections: a header and its samples
  std::uint32_t withSoundTable = 0;     // entries of two sections: the header of the entry before them and a table of sounds
  std::uint32_t withTables = 0;         // entries of three sections: a header, a table of sounds and a third section this reader does not read
  std::uint32_t tablesRead = 0;         // the tables of sounds (second sections of the two shapes above) read by `readSoundBankTable`
  std::uint64_t tableRecords = 0;       // their records
  std::uint64_t recordsOfOtherKind = 0; // records whose kind is not 0, 1 or 2 (a sound no voice serves, fields-sound.md 8)
  std::uint64_t recordsOfOtherAttributes = 0;  // records whose first halfword is not 0
  std::uint32_t tablesLongerThanTones = 0;     // tables with more records than the header has tones
  std::uint32_t slotsPastCount = 0;     // headers with a used program slot at or past the header's count of program slots (the game never reads it: must be 0)
  std::uint64_t programs = 0;
  std::uint64_t tones = 0;
  std::uint64_t reverbTones = 0;
  std::uint64_t samples = 0;            // decoded samples
  std::uint64_t loopedSamples = 0;
  std::uint64_t frames = 0;             // their PCM frames
  std::uint64_t digest = 0;             // FNV-1a over each entry's number and bytes, in entry order (of the entries that could be read)
  std::uint64_t pcmDigest = 0;          // FNV-1a over each decoded sample's loop start (or -1) and frames, in entry and sample order
  std::vector<std::string> problems;    // one per entry that failed, in entry order
};

// Reads every bank entry. An entry that cannot be read, parsed or decoded, or a second section that is neither its header's samples nor the table of sounds of the
// entry before it, is a problem in the result and a figure that falls short of its total.
SoundSurvey surveySoundBanks(R5Archive& archive, const ReleaseInfo& release);

}  // namespace kamata::assets
