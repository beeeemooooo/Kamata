#pragma once
// The game's data the cars' sound reads, as values (docs/behaviour/car-sound.md 5, slice Q3d-2): the constants of the hearing and of each effect (gp - 0x6E28 to gp - 0x6CE0, the
// still vector, the table of pitch steps), the engines' volume in percent and the options' levels and ceilings. They are what the loader reads from the user's executable
// (`load::loadCarSoundData`); the stages take them as `SimData`.
#include <array>
#include <cstdint>

#include "core/vec4.h"
#include "sim/car_sound_constants.h"
#include "sim/engine_bank.h"

namespace kamata::sim {

struct CarSoundData {
  std::uint32_t loaded = 0;          // 1 when the loader made these (a run whose data the V1 layer made from a recording's memory has none: the cars' sound does not run then)
  HearingConstants hearing{};         // the one hearing, which holds the heading the contact's pan and the landing read too
  float volumeCap = 0;               // gp - 0x6D28: the cap of every effect's volume (the one copy)
  ConeConstants cone{};
  std::array<std::int32_t, kPitchStepCount> pitchSteps{};
  EngineVolumeConstants engineVolume{};
  EffectVolume effectVolume{};
  PassingConstants passing{};
  TyreConstants tyre{};
  NodeMarkSoundConstants nodeMarks{};
  SurfaceConstants surface{};
  ContactSoundConstants contact{};
  LandingConstants landing{};
  RoadNoiseConstants road{};
  MarkSoundConstants marksOneScreen{}, marksSplit{};
  RainConstants rain{};
  float nearestLimit = 0;            // gp - 0x6D34: the farthest a car's distance is looked for (0x29F310)
  float bedSpeedFloor = 0;           // gp - 0x6D30: the first car's speed the beds sound below
  float loweredScale = 0;            // gp - 0x6D2C: the music's level while the announcer talks
  core::Vec4 stillVelocity{};          // 0x312280: the velocity of a listener that jumped
  std::array<std::int32_t, kEngineNumbers> enginePercents{};  // 0x1E365F0: an engine's volume in percent
  std::array<std::int32_t, 5> engineCeilings{};               // 0x1E37450: the ceilings of a layer's level (EngineMix)
};

}  // namespace kamata::sim
