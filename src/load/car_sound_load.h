#pragma once
// The game's data the cars' sound reads (`sim::CarSoundData`, docs/behaviour/car-sound.md 5): the floats at gp - 0x6E28 to gp - 0x6CE0 and the still vector, the table of pitch
// steps, the engines' volume in percent, and the defaults of what the options' screens set (the levels and the ceilings of the engines: D671's kind, an accepted debt until K8).
// `readCarSoundData` reads the words through any `Words` that answers `f32(address)` and `s32(address)` (the executable's `ImageReader`, or a test's memory), so that a test can
// read the same table from the words the oracle captured and compare it with the loader's; the percents are made by a function that stores immediates (0x29BDB8), read by the
// template of its places as the table of ranges is (`loadSoundRanges`, D618, D620).
#include <cstdint>

#include "assets/executable_image.h"
#include "core/outcome.h"
#include "sim/car_sound_data.h"

namespace kamata::load {

inline constexpr std::uint32_t kCarSoundGlobalPointer = 0x33A670;  // gp of the US release (D620)
inline constexpr std::uint32_t kPitchStepTable = 0x310A70, kStillVector = 0x312280;

// The words that need no code to be read: the constants of every effect and of the hearing. The ceilings and percents are the caller's (`loadEngineCeilings`, `loadEnginePercents`); the options' levels are the ramps'
// (`sim::soundLevelOptionsOf`, `loadRampLevels`).
template <class Words>
sim::CarSoundData readCarSoundData(Words& words) {
  const auto gp = [&words](std::uint32_t below) { return words.f32(kCarSoundGlobalPointer - below); };
  sim::CarSoundData d;
  const sim::PanConstants pan{gp(0x6D18), gp(0x6D14), gp(0x6D10)};
  d.hearing = {{gp(0x6D24), gp(0x6D20), gp(0x6D1C)}, gp(0x6D0C), gp(0x6D08), gp(0x6D04), gp(0x6D00), gp(0x6CFC), gp(0x6CF8), gp(0x6CF4), gp(0x6CF0), gp(0x6CEC), gp(0x6CE8), gp(0x6CE4), gp(0x6CE0)};
  d.cone = {gp(0x6E04), gp(0x6E00), gp(0x6DFC), gp(0x6DF8), gp(0x6DF4), gp(0x6DF0), gp(0x6DEC), gp(0x6DE8)};
  for (std::size_t i = 0; i < d.pitchSteps.size(); ++i) d.pitchSteps[i] = words.s32(kPitchStepTable + 4 * static_cast<std::uint32_t>(i));
  d.volumeCap = gp(0x6D28);
  d.engineVolume = {gp(0x6E28), gp(0x6E24)};
  d.effectVolume = {gp(0x6E20), gp(0x6E1C)};
  d.passing = {gp(0x6E18), gp(0x6E14), gp(0x6E10), gp(0x6E0C)};
  d.tyre = {gp(0x6DE4), gp(0x6DE0), gp(0x6DDC), gp(0x6DD8)};
  d.nodeMarks = {gp(0x6DD4), gp(0x6DD0)};
  d.surface = {gp(0x6DCC), gp(0x6DC8)};
  d.contact = {gp(0x6DC4), gp(0x6DC0), gp(0x6DBC), pan};
  sim::LandingConstants& l = d.landing;
  l.loudnessCeiling = gp(0x6DB8);
  l.edgeScale = gp(0x6DB4);
  l.halfTurn = gp(0x6DB0);
  l.turn = gp(0x6DAC);
  l.nodeBias = gp(0x6DA8);
  l.foldWrap = gp(0x6DA4);
  l.foldBase = gp(0x6DA0);
  l.risingBase = gp(0x6D9C);
  l.risingLimit = gp(0x6D98);
  l.fallingBase = gp(0x6D94);
  l.fallingLimit = gp(0x6D90);
  l.risingTail = gp(0x6D8C);
  l.fallingTail = gp(0x6D88);
  l.rideAngle = gp(0x6D84);
  l.first = {gp(0x6D80), gp(0x6D7C), gp(0x6D78)};
  l.second = {gp(0x6D74), gp(0x6D70), gp(0x6D6C)};
  d.road = {gp(0x6D68), gp(0x6D64), gp(0x6D60)};
  d.marksOneScreen = {gp(0x6D5C), gp(0x6D58), gp(0x6D54), gp(0x6D50), gp(0x6D4C)};
  d.marksSplit = {1.0f, 1.0f, gp(0x6D48), gp(0x6D44), gp(0x6D40)};
  d.rain = {gp(0x6D3C), gp(0x6D38)};
  d.nearestLimit = gp(0x6D34);
  d.bedSpeedFloor = gp(0x6D30);
  d.loweredScale = gp(0x6D2C);
  d.stillVelocity = {words.f32(kStillVector), words.f32(kStillVector + 4), words.f32(kStillVector + 8), words.f32(kStillVector + 12)};
  return d;
}

// The five ceilings of the engines' layers (the table at 0x1E37450, read by 0x29A7C8: [0] and [1] a player's car on one screen, [2] in the replay or the split, [3] the other cars on one
// screen, [4] in the replay or the split), from the immediates 0x29BDB8 stores into it at boot (its only writer; 32000, 30000, 28000, 32976, 21390 in the US release). Fails when a
// place of the template is not the instruction it names. Before this (D688) they were the oracle's r4 memory, which never held [4] (r4 runs one screen only) and gave it 0.
core::Outcome<std::array<std::int32_t, 5>> loadEngineCeilings(const assets::ExecutableImage& image);

// The engines' volume in percent (the table at 0x1E365F0, a word for each engine number), from the immediates the function at 0x29BDB8 stores into it. Fails when a place of the
// template is not the instruction it names (another release of the game).
core::Outcome<std::array<std::int32_t, sim::kEngineNumbers>> loadEnginePercents(const assets::ExecutableImage& image);

// All of it: the constants, the percents and the defaults.
core::Outcome<sim::CarSoundData> loadCarSoundData(const assets::ExecutableImage& image);

}  // namespace kamata::load
