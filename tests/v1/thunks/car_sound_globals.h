#pragma once
// The words of the game's data the car sound's functions read (docs/behaviour/car-sound.md 2): the constants of the wraps of an angle, of the pan, of the cone and of the hearing,
// named once for the thunks of sound_space.h.
#include <cstdint>

#include <array>

#include "sim/engine_voice_stage.h"
#include "sim/sound_hearing.h"
#include "sim/sound_space.h"
#include "thunk.h"

namespace kamata::v1::globals {

inline constexpr std::uint32_t kRingNodeCountFromGp = 0x592C;  // the number of nodes of the ring (0x299178)

inline float fromGp(Call& call, std::uint32_t below) { return call.readFloat(call.globalPointer() - below); }

inline sim::HeadingConstants headingConstants(Call& call) { return {fromGp(call, 0x6D24), fromGp(call, 0x6D20), fromGp(call, 0x6D1C)}; }
inline sim::PanConstants panConstants(Call& call) { return {fromGp(call, 0x6D18), fromGp(call, 0x6D14), fromGp(call, 0x6D10)}; }
inline sim::ConeConstants coneConstants(Call& call) {
  return {fromGp(call, 0x6E04), fromGp(call, 0x6E00), fromGp(call, 0x6DFC), fromGp(call, 0x6DF8), fromGp(call, 0x6DF4), fromGp(call, 0x6DF0), fromGp(call, 0x6DEC), fromGp(call, 0x6DE8)};
}

inline constexpr std::uint32_t kPitchStepTable = 0x310A70;  // 512 words: the pitch step of the Doppler ratio (0x2A1748)

// The constants of 0x2A1748 (gp - 0x6D24 to - 0x6CE0) and its table of pitch steps.
inline sim::HearingConstants hearingConstants(Call& call) {
  return {headingConstants(call), fromGp(call, 0x6D0C), fromGp(call, 0x6D08), fromGp(call, 0x6D04), fromGp(call, 0x6D00), fromGp(call, 0x6CFC), fromGp(call, 0x6CF8),
          fromGp(call, 0x6CF4), fromGp(call, 0x6CF0), fromGp(call, 0x6CEC), fromGp(call, 0x6CE8), fromGp(call, 0x6CE4), fromGp(call, 0x6CE0)};
}
inline std::array<std::int32_t, sim::kPitchStepCount> pitchSteps(Call& call) {
  std::array<std::int32_t, sim::kPitchStepCount> steps;
  for (std::size_t i = 0; i < steps.size(); ++i) steps[i] = call.readS32(kPitchStepTable + 4 * static_cast<std::uint32_t>(i));
  return steps;
}

// The cars' engine sound's records in the game's memory (0x29A7C8, 0x29A8D8, 0x29AC38): the mode byte, the option word and the five ceilings of a layer's level; each car's
// record of its engine voices for each listener (0x98 bytes, 20 cars of them to a listener's 0xBE0); the banks of the engines' layers (0x1840 bytes each: the records of two
// sets of 16 from 0x10, the first sound's number at 0x1800).
inline constexpr std::uint32_t kEngineModeByte = 0x1E37440, kEngineOptionWord = 0x1DC0B14, kEngineCeilings = 0x1E37450;
inline constexpr std::uint32_t kEngineSlots = 0x1D9A948, kEngineSlotsBytes = 0x98, kEngineListenerBytes = 0xBE0, kEngineHandlesAt = 0x18, kEngineSetHandlesBytes = 0x40;
inline constexpr std::uint32_t kEngineBanks = 0x1D7C380, kEngineBankBytes = 0x1840, kEngineBankOfNumber = 0x1D9A880, kEnginePercents = 0x1E365F0, kEngineFirstGroupAt = 0x1800;
inline constexpr std::uint32_t kEngineRecordsAt = 0x10, kEngineSetBytes = 0x840, kEngineRecordBytes = 0x84;

inline std::uint32_t engineSlotsAt(std::uint32_t car, std::uint32_t listener) { return kEngineSlots + car * kEngineSlotsBytes + listener * kEngineListenerBytes; }

inline sim::EngineMix engineMix(Call& call) {
  sim::EngineMix mix;
  mix.mode = call.readS8(kEngineModeByte);
  mix.optionIsOne = call.readS32(kEngineOptionWord) == 1;
  for (std::uint32_t i = 0; i < mix.ceilings.size(); ++i) mix.ceilings[i] = call.readS32(kEngineCeilings + 4 * i);
  return mix;
}

// The record of a car's engine voices for a listener; the handle of each part is the address of its word in the table.
inline sim::EngineVoiceSlots readEngineSlots(Call& call, std::uint32_t at) {
  sim::EngineVoiceSlots slots;
  slots.set = call.readS32(at);
  for (std::uint32_t s = 0; s < sim::kEngineSets; ++s) slots.held[s] = call.readU8(at + 4 + s);
  for (std::uint32_t part = 0; part < sim::kEngineParts; ++part) slots.state[part] = call.readU8(at + 6 + part);
  for (std::uint32_t s = 0; s < sim::kEngineSets; ++s)
    for (std::uint32_t part = 0; part < sim::kEngineParts; ++part) slots.handles[s][part] = at + kEngineHandlesAt + s * kEngineSetHandlesBytes + 4 * part;
  return slots;
}
inline void writeEngineSlots(Call& call, std::uint32_t at, const sim::EngineVoiceSlots& slots) {
  call.writeU32(at, static_cast<std::uint32_t>(slots.set));
  for (std::uint32_t s = 0; s < sim::kEngineSets; ++s) call.writeU8(at + 4 + s, slots.held[s]);
  for (std::uint32_t part = 0; part < sim::kEngineParts; ++part) call.writeU8(at + 6 + part, slots.state[part]);
}

inline sim::EngineCurve readEngineCurve(Call& call, std::uint32_t at) {
  sim::EngineCurve curve;
  for (std::uint32_t i = 0; i < sim::kEngineCurvePoints; ++i) {
    curve.revs[i] = static_cast<std::int16_t>(call.readU16(at + 2 * i));
    curve.values[i] = static_cast<std::int16_t>(call.readU16(at + 2 * static_cast<std::uint32_t>(sim::kEngineCurvePoints) + 2 * i));
  }
  return curve;
}

// A record of a bank: `record` is its first byte (the bank's start and 0x10, its set and part).
inline sim::EngineLayer readEngineLayer(Call& call, std::uint32_t record) {
  sim::EngineLayer layer;
  layer.tone = call.readS32(record);
  layer.curves.pitchNote = static_cast<std::int16_t>(call.readU16(record + 8));
  layer.curves.pitchSpan = static_cast<std::int16_t>(call.readU16(record + 0xA));
  layer.followsSpeed = static_cast<std::int16_t>(call.readU16(record + 0xC));
  layer.startChance = static_cast<std::int16_t>(call.readU16(record + 0xE));
  layer.width = static_cast<std::int16_t>(call.readU16(record + 0x10));
  layer.lowAt = static_cast<std::int16_t>(call.readU16(record + 0x12));
  layer.highAt = static_cast<std::int16_t>(call.readU16(record + 0x14));
  layer.mixWeight = call.readU16(record + 0x16);
  layer.fadeWeight = call.readU16(record + 0x18);
  layer.curves.pitch = readEngineCurve(call, record + 0x1A);
  layer.curves.volume = readEngineCurve(call, record + 0x4A);
  return layer;
}
inline sim::EngineBank readEngineBank(Call& call, std::uint32_t bank) {
  sim::EngineBank result;
  result.firstGroup = call.readS32(bank + kEngineFirstGroupAt);
  for (std::uint32_t s = 0; s < sim::kEngineSets; ++s)
    for (std::uint32_t part = 0; part < sim::kEngineParts; ++part) result.layers[s][part] = readEngineLayer(call, bank + kEngineRecordsAt + s * kEngineSetBytes + part * kEngineRecordBytes);
  return result;
}

// The cars' sound records (0x90 bytes from 0x1E36820: the model byte at +1 and the class byte at +2) and the two tables of rows that say which engine a car has (45 rows of ten
// words each: the engine's number, the archive entry of its bank, eight numbers).
inline constexpr std::uint32_t kSoundRecords = 0x1E36820, kSoundRecordBytes = 0x90, kPlayersEngineRows = 0x311270, kOthersEngineRows = 0x311978;
inline constexpr std::uint32_t kEngineRowBytes = 0x28;

inline sim::EngineSoundTables::Rows readEngineRows(Call& call, std::uint32_t at) {
  sim::EngineSoundTables::Rows rows;
  for (std::uint32_t model = 0; model < sim::kEngineModels; ++model) {
    for (std::uint32_t carClass = 0; carClass < sim::kEngineClasses; ++carClass) {
      const std::uint32_t row = at + model * sim::kEngineClasses * kEngineRowBytes + carClass * kEngineRowBytes;
      sim::EngineSoundRow& out = rows[model][carClass];
      out.engine = call.readS32(row);
      out.bank = call.readS32(row + 4);
      for (std::uint32_t n = 0; n < sim::kEngineRowParameters; ++n) out.parameters[n] = call.readS32(row + 8 + 4 * n);
    }
  }
  return rows;
}
inline sim::EngineSoundTables engineRows(Call& call) { return {readEngineRows(call, kPlayersEngineRows), readEngineRows(call, kOthersEngineRows)}; }

}  // namespace kamata::v1::globals
