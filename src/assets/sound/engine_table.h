#pragma once
// The engine sound's table of a bank entry of three sections (docs/formats/SOUND_BANK.md 4b): its third section holds records, 32 of them in two groups of 16, each with two
// curves of 12 points over the engine's revs: a pitch curve (what the pitch is made of) and a volume curve. The game's code reads them to sound a car's engine
// (docs/behaviour/car-sound.md 4). This is the format as plain fields; what the numbers do is the simulation's (`sim/engine_curve.h`).
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {

// One curve of an engine record: 12 points over the engine's revs, each a revs value and the curve's value there (the simulation's own type is `sim::EngineCurve`; `load` converts).
inline constexpr std::size_t kEngineCurvePoints = 12;
struct EngineCurve {
  std::array<std::int16_t, kEngineCurvePoints> revs{};
  std::array<std::int16_t, kEngineCurvePoints> values{};

  bool operator==(const EngineCurve&) const = default;
};

struct EngineRecord {
  std::int32_t slot = -1;         // +0x00: -1 in 803 of the 1,376 records of the owner's disc, else 0 to 11 (assumed: which of the engine's sounds the record belongs to)
  std::int32_t sampleWord = 0;    // +0x04: 60 to 73 on the disc (assumed: the sample of the layer)
  std::int16_t pitchNote = 0;     // +0x08: the note the pitch curve starts from (48 on the disc)
  std::int16_t pitchSpan = 0;     // +0x0A: what the pitch curve's value spans, in 128ths of a note (3072 on the disc: 24 notes)
  // +0x0C to +0x19: seven 16-bit words the game's engine functions read (0x29A7C8, 0x29A8D8, 0x29AC38; docs/behaviour/car-sound.md 4.3); the roles are assumed from the arithmetic.
  std::int16_t followsSpeed = 0;  // +0x0C: not zero when the layer's revs are the car's speed in place of the revs it is given
  std::int16_t startChance = 0;   // +0x0E: a draw of a byte over this starts the layer's voice
  std::int16_t width = 0;         // +0x10: how many ticks, past `lowAt`, the layer takes to come to full level
  std::int16_t lowAt = 0;         // +0x12: the ticks a set has held before the layer sounds
  std::int16_t highAt = 0;        // +0x14: the ticks the other set must have held for the layer to be started
  std::uint16_t mixWeight = 0;    // +0x16: below 255, the share of the volume that is the car's level (the rest follows its clutch)
  std::uint16_t fadeWeight = 0;   // +0x18: below 255, how far the fade of the call lowers the volume
  EngineCurve pitch;              // +0x1A: 12 revs, then 12 values
  EngineCurve volume;             // +0x4A
  std::int16_t lastWord = 0;      // +0x7A: 0, -1 or a small number on the disc

  bool operator==(const EngineRecord&) const = default;
};

struct EngineTable {
  std::uint32_t identifier = 0;      // the header's first word: 47, 49 or 51 on the disc (assumed: the sound's number)
  std::uint32_t recordsPerGroup = 0; // 16
  std::vector<EngineRecord> records; // a multiple of `recordsPerGroup`, in order: group 0's records, then group 1's

  bool operator==(const EngineTable&) const = default;
};

// Reads the third section of a three-section entry. Fails, saying what is wrong, for a section whose length is not a 16-byte header and a whole number of groups of
// records, a group size that is not 16, header words after the second that are not zero, and bytes after a record's last field that are not zero.
core::Outcome<EngineTable> readEngineTable(std::span<const std::uint8_t> section);

}  // namespace kamata::assets
