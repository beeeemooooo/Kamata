#pragma once
// A sound bank of the disc (docs/formats/SOUND_BANK.md): programs of tones, each tone a sample with the note it was recorded at, its level, its place between left and right
// and its envelope. The header and the samples are two sections of an archive entry, and some entries hold a header with no samples, so the two can be read apart;
// `readSoundBankEntry` reads a whole entry and says which shape it has. The file's packed fields are resolved to values here and none is kept.
#include <cstdint>
#include <span>
#include <vector>

#include "assets/sound/sound_envelope.h"
#include "assets/sound/sound_sample.h"
#include "core/outcome.h"

namespace kamata::assets {

// One tone: which sample sounds for a range of notes, and how. A level or a pan above 127 is refused by the reader.
struct SoundTone {
  std::uint8_t priority = 0;
  bool reverb = false;           // the tone is sent to the reverb (mode 4 of the file; the other mode of the disc is 0)
  std::uint8_t volume = 0;       // 0 to 127
  std::uint8_t pan = 0;          // 0 (left) to 127 (right), 64 the middle
  std::uint8_t centreNote = 0;   // the note the sample plays at its own rate, in semitones
  std::uint8_t centreFine = 0;   // and the fraction of a semitone above it, in 128ths
  std::uint8_t lowestNote = 0;   // the notes the tone answers to, both ends included
  std::uint8_t highestNote = 0;
  std::uint8_t bendDown = 0;     // the pitch bend's range, in semitones
  std::uint8_t bendUp = 0;
  core::SoundEnvelope envelope;
  std::uint16_t sample = 0;      // an index into the bank's samples (the file counts from 1; this counts from 0)

  bool operator==(const SoundTone&) const = default;
};

// A program: the tones one instrument is made of. `slot` is the program's number in the file (0 to 127), which is what a sound call names.
struct SoundProgram {
  std::uint8_t slot = 0;
  std::uint8_t volume = 0;  // 0 to 127
  std::uint8_t pan = 0;     // as a tone's
  std::vector<SoundTone> tones;

  bool operator==(const SoundProgram&) const = default;
};

struct SoundBankHeader {
  std::uint8_t volume = 0;                 // the bank's own level, 0 to 127
  std::uint8_t pan = 0;
  std::uint16_t programCount = 0;          // how many program slots the header counts (the game reads the first this many, so a used slot at or past it is never read)
  std::vector<SoundProgram> programs;      // in slot order
  std::vector<std::uint32_t> sampleBytes;  // the length of each sample's blocks, in the order the samples section holds them

  bool operator==(const SoundBankHeader&) const = default;
};

// Reads a bank's header section. Fails, saying what is wrong, for: a section shorter than its tables, a magic that is not "pBAV", a version that is not 7, more used
// program slots than the header counts tone blocks, a program of more than 16 tones, a level or a pan above 127, a tone whose sample number is 0 or past the count of
// samples or whose lowest note is above its highest, a sample count above 255, and what this reader does not carry because no tone of the disc has it: a tone mode other
// than 0 and 4, a vibrato or a portamento. The fields docs/formats/SOUND_BANK.md 2 and 3 mark "not checked" are skipped.
core::Outcome<SoundBankHeader> parseSoundBankHeader(std::span<const std::uint8_t> section);

// Decodes the samples section a header describes: the samples lie one after another, each `sampleBytes[i]` long. Fails for a section whose length is not the sum of the
// lengths, and for a sample `decodeEndedSample` refuses (the message names the sample).
core::Outcome<std::vector<SoundSample>> decodeSoundBankSamples(const SoundBankHeader& header, std::span<const std::uint8_t> section);

// The three shapes of a bank entry (docs/formats/SOUND_BANK.md 1).
enum class SoundBankEntryShape : std::uint8_t {
  Samples,     // the header and its samples
  SoundTable,  // the header and a table of sounds (not read)
  Tables       // the header and two tables (not read)
};

struct SoundBankEntry {
  SoundBankEntryShape shape = SoundBankEntryShape::Samples;
  SoundBankHeader header;
  std::vector<SoundSample> samples;  // decoded for the shape Samples; empty for the others
};

// Reads one bank entry (a pack). The second section of a pack of two is the samples when it is as long as the header's sample lengths add up to, and the table of sounds
// otherwise (ours: docs/formats/SOUND_BANK.md 1). Fails for a pack that is not of two or three sections, a section the pack cannot give, and what the two functions above
// refuse.
core::Outcome<SoundBankEntry> readSoundBankEntry(std::span<const std::uint8_t> pack);

}  // namespace kamata::assets
