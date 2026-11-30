#pragma once
// What the cars' engine sound is made of (docs/behaviour/car-sound.md 4): an engine bank (the layers of one engine's sound: 2 sets of 16 parts, each a tone of the bank's
// sounds with its curves and marks), the rows that say which engine a car has (0x311270, 0x311978) and what each car keeps between ticks (the part of the table at 0x1D9A94C
// that is its own: which set sounded last tick, how long each set has held, what each part's voice is doing, and the handles the parts' voices are held by). The bank is
// read at load (`load::loadEngineBanks`, from `assets::EngineTable`); the rows are the executable's. The roles are assumed from the arithmetic.
#include <array>
#include <cstddef>
#include <cstdint>

#include "sim/engine_curve.h"
#include "sim/sim_fault.h"
#include "sim/sound_record.h"

namespace kamata::sim {

inline constexpr std::size_t kEngineSets = 2, kEngineParts = 16, kEngineCars = 20, kEngineListeners = 2;
// The engines the game numbers (the short table at 0x1D9A880 that says which block of the banks holds an engine has this many places: it ends where the cars' table at 0x1D9A948 begins).
// A bound of ours from the guest's layout (D699): the loader and the stage refuse a number beyond it.
inline constexpr std::size_t kEngineNumbers = 100;

// One record of a bank: the tone of the bank's sounds this part plays (-1 for none), the curves of the pitch and the volume over the revs, and the marks the game's engine
// functions read (the fields of `assets::EngineRecord` of the same names).
struct EngineLayer {
  std::int32_t tone = -1;
  EngineCurves curves;
  std::int16_t followsSpeed = 0, startChance = 0, width = 0, lowAt = 0, highAt = 0;
  std::uint16_t mixWeight = 0, fadeWeight = 0;

  bool operator==(const EngineLayer&) const = default;
};

struct EngineBank {
  std::int32_t firstGroup = 0;  // the number of the sound group of the bank's first tone (a part's group is this plus its tone)
  std::array<std::array<EngineLayer, kEngineParts>, kEngineSets> layers;  // [set][part]

  bool operator==(const EngineBank&) const = default;
};

// What a part's voice is doing (the byte a car keeps for each part).
inline constexpr std::uint8_t kPartIdle = 0, kPartStarted = 1, kPartSilent = 2;

// A car's engine voices, as seen from one listener (the 0x98 bytes of the table at 0x1D9A948 that are one car's for one listener).
struct EngineVoiceSlots {
  std::int32_t set = 0;                                      // the set that sounded last tick (-1 none: the set-up of the cars' sound writes it; a state of zeros has 0)
  std::array<std::uint8_t, kEngineSets> held{};              // how many ticks each set has held, up to 255
  std::array<std::uint8_t, kEngineParts> state{};            // what each part's voice is doing (`kPart...`)
  std::array<std::uint8_t, 2> tailPadding{};                     // not a field: the two bytes the table leaves before its handles, kept so that a copy, a comparison and a hash see them
  std::array<std::array<HandleRef, kEngineParts>, kEngineSets> handles{};  // the handle each part of each set holds its voice by

  bool operator==(const EngineVoiceSlots&) const = default;
};

// A row of the executable's tables of the cars' engines: the engine's number, the archive entry of its bank, and eight numbers the car sound reads (0x29A9B0).
inline constexpr std::size_t kEngineModels = 15, kEngineClasses = 3, kEngineRowParameters = 8;
struct EngineSoundRow {
  std::int32_t engine = 0;
  std::int32_t bank = 0;
  std::array<std::int32_t, kEngineRowParameters> parameters{};

  bool operator==(const EngineSoundRow&) const = default;
};

// The rows of the two tables, for the first two cars (the players') and for the others, each by the car's model and class.
struct EngineSoundTables {
  using Rows = std::array<std::array<EngineSoundRow, kEngineClasses>, kEngineModels>;
  Rows players{}, others{};

  bool operator==(const EngineSoundTables&) const = default;
};

// 0x29AA58 and 0x29A9B0 pick the row by the car's number (below 2: the players' table) and the two bytes of its sound record (model below 15, class below 3: the loader
// 0x299540 keeps them there). A record that holds others is not one the loader made: `SimFault`, where the original would read past its table.
inline const EngineSoundRow& engineSoundRow(const EngineSoundTables& tables, std::int32_t car, std::uint8_t model, std::uint8_t carClass) {
  if (model >= kEngineModels || carClass >= kEngineClasses) throw SimFault("car sound: a car's model or class is outside the engine rows");
  return (car < 2 ? tables.players : tables.others)[model][carClass];
}

// 0x29AA58: the number of the engine a car has.
inline std::int32_t engineNumber(const EngineSoundTables& tables, std::int32_t car, std::uint8_t model, std::uint8_t carClass) { return engineSoundRow(tables, car, model, carClass).engine; }

// 0x29A9B0: one of the row's numbers (0 to 7).
inline std::int32_t engineRowParameter(const EngineSoundTables& tables, std::int32_t car, std::uint8_t model, std::uint8_t carClass, std::int32_t n) {
  if (n < 0 || static_cast<std::size_t>(n) >= kEngineRowParameters) throw SimFault("car sound: a row's parameter number is outside the row");
  return engineSoundRow(tables, car, model, carClass).parameters[static_cast<std::size_t>(n)];
}

}  // namespace kamata::sim
