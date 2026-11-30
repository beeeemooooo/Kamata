#pragma once
// The game's constants the cars' sound reads (docs/behaviour/car-sound.md 5), as plain structs of values and nothing else: the heading, pan, cone and hearing of the sound in space, the
// options' levels, and what each effect reads (the engine's volume, the car's own voices, the passing cars, the tyres, the marks of the course, the surface, the contact, the landing,
// the marks, the rain, the road). The loader fills them from the user's executable (`load::loadCarSoundData`, which `sim::CarSoundData` holds); the stages take them as arguments.
// A value the game shares is held once: the effects' volume cap (gp - 0x6D28), the hearing (which holds the heading) and the ring's size are arguments of the functions that read them
// (`CarSoundData::volumeCap`, `hearing`, `CarSoundWorld::ringNodes`), not copies in each effect's struct. The roles are assumed from the arithmetic.
#include <array>
#include <cstddef>
#include <cstdint>

namespace kamata::sim {

// 0x2A1600: the heading of the direction (x, z) as an angle from the z axis turned to the other side (the arctangent of -x over z), moved by `offset` and wrapped
// into [0, limit] by `wrapUp` below zero and `limit` above. The three constants are the game's (gp - 0x6D24, - 0x6D20, - 0x6D1C: pi, 2 pi, 2 pi in the game).
struct HeadingConstants {
  float offset, wrapUp, limit;
};

// 0x2A1660: the pan byte of a source heard from a listener looking along a view: the view delta as a share of a turn in 255 steps, plus 0x40, in a byte. The constants are the
// game's (gp - 0x6D18, - 0x6D14, - 0x6D10; 2 pi three times).
struct PanConstants {
  float wrapUp, limit, turn;
};

// 0x29CAD0: how much the car's own heading lies inside the cone the game allows, as a factor from 0 to `farValue`. The eight constants are the game's (gp - 0x6E04 to - 0x6DE8).
struct ConeConstants {
  float upper, wrapDown, lower, wrapUp, margin, slope, cutoff, farValue;
};

// The game's constants of 0x2A1748, by their offset below the global pointer (gp - 0x6D24 to - 0x6D1C are the heading's, `heading`).
struct HearingConstants {
  HeadingConstants heading;
  float panWrapUp, panLimit, panTurn;                                   // 0x6D0C, 0x6D08, 0x6D04: 2 pi in the game
  float deltaLimit;                                                     // 0x6D00: pi; a view delta above it is given as one turn less
  float elevationLimit, elevationWrapDown, elevationFloor, elevationWrapUp;  // 0x6CFC, 0x6CF8, 0x6CF4, 0x6CF0: pi, 2 pi, -pi, 2 pi
  float listenerSpeedCap, sourceSpeedCap;                               // 0x6CEC, 0x6CE8: 339 in the game
  float lowerFactor, higherFactor;                                      // 0x6CE4, 0x6CE0: 256 / 9 in the game; the steps per unit of the Doppler ratio below and above one
};

// The size of the table of pitch steps the hearing reads (the table at 0x310A70).
inline constexpr std::size_t kPitchStepCount = 512;

// What the options give the four levels (0x299388): for each, the choice made (a byte, at 0x334380) and the 16 levels it picks from (a halfword of a word each, 0x1E37468 and 0x40 a level).
inline constexpr std::size_t kOptionLevels = 4, kOptionChoices = 16;
struct SoundLevelOptions {
  std::array<std::uint8_t, kOptionLevels> choice{};
  std::array<std::array<std::uint16_t, kOptionChoices>, kOptionLevels> level{};
};

// The constants of the engines' volume (gp - 0x6E28, gp - 0x6E24).
struct EngineVolumeConstants {
  float scaleOneScreen = 0, scaleInMode = 0;
};

// The game's constants of the effects' volume (gp - 0x6E20, gp - 0x6E1C: a player's car's volume scale and the speed scale of its fall).
struct EffectVolume {
  float playerScale = 0, speedScale = 0;
};

// The game's constants of 0x29C700 (gp - 0x6E18 to - 0x6E0C).
struct PassingConstants {
  float elevationShare = 0, azimuthShare = 0, reach = 0, loudnessScale = 0;
};

// The game's constants of 0x29CB88 (gp - 0x6DE4 to - 0x6DD8): the speed the tyres start to sound at and the range of speeds over which they rise, and the scales of the
// listener's speed backwards and forwards.
struct TyreConstants {
  float speedStart = 0, speedRange = 0, backScale = 0, forwardScale = 0;
};

// The game's constants of 0x29CE10 (gp - 0x6DD4, - 0x6DD0: the volume's ceiling and its scale of the speed).
struct NodeMarkSoundConstants {
  float volumeCeiling = 0, volumeScale = 0;
};

// The game's constants of 0x29D150 (gp - 0x6DCC, - 0x6DC8: the volume's ceiling and its scale of the speed).
struct SurfaceConstants {
  float volumeCeiling = 0, volumeScale = 0;
};

// The game's constants of 0x29D3C8: the loudness of a contact from the closing speed (gp - 0x6DC4 and - 0x6DC0: a scale and a base; gp - 0x6DBC: the ceiling) and the pan
// constants of 0x2A1660.
struct ContactSoundConstants {
  float loudnessScale = 0, loudnessBase = 0, loudnessCeiling = 0;
  PanConstants pan;
};

// The constants a landing takes for one of the two edges: how far (the angle) the car is turned from the road's for the sound to be the landing's, and the volume scales of the
// surface voice and of the landing.
struct LandingEdge {
  float angleLimit = 0, surfaceScale = 0, landScale = 0;
};

// The game's constants of 0x29D850 (gp - 0x6DB8 to - 0x6D6C; the values are in the executable, the roles assumed from the arithmetic): the loudness ceiling and the scale of the
// node's offsets; the angles that bring the car's heading against the node's into a fold (a turn and a half turn, the node's bias, the wrap and the fold's base); the line of the
// volume over the angle on each side (a base, a limit and a tail added to the amount); the angle from which the ride voice starts; and the two edges'.
struct LandingConstants {
  float loudnessCeiling = 0, edgeScale = 0;
  float halfTurn = 0, turn = 0, nodeBias = 0, foldWrap = 0, foldBase = 0;
  float risingBase = 0, risingLimit = 0, fallingBase = 0, fallingLimit = 0, risingTail = 0, fallingTail = 0;
  float rideAngle = 0;
  LandingEdge first, second;
};

// The game's constants of the marks' sounds (0x29E1D0: gp - 0x6D5C to - 0x6D4C; 0x29E490: gp - 0x6D48 to - 0x6D40, and its limits are the listener's own: shares of 1).
struct MarkSoundConstants {
  float elevationShare = 1, azimuthShare = 1, farGain = 0, nearGain = 0, distanceScale = 0;
};

// The game's constants of 0x29E6E8 (gp - 0x6D3C: the speed the rain's noise starts at; gp - 0x6D38: the ceiling of its loudness).
struct RainConstants {
  float speedStart = 0, loudnessCeiling = 0;
};

// The game's constants of 0x29DE90 (gp - 0x6D68: the scale of the speed in the volume; gp - 0x6D64: the distance's scale; gp - 0x6D60: the speed under which the road is silent).
struct RoadNoiseConstants {
  float speedScale = 0, distanceScale = 0, silentBelow = 0;
};

}  // namespace kamata::sim
