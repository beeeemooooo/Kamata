#pragma once
// What the cinematic's character is, in one tick of a 3D shot, as plain data (docs/behaviour/cinematic.md 7.5; D850): which of its 44 parts are drawn, where it stands, how it is lit, and the numbers the animation reads (the
// tracks' index and frame, the vertex animation sets). Filled by `ui::characterFacts` from the shot's tables; nothing here is a graphics type or a pointer. The part's meshes, textures and draw modes are load-time facts
// of the assets (`assets::CinematicCharacterDraw`), not per tick.
//
// The light is the two matrices the game builds every tick of a 3D shot from the shot's light table (`0x2CA8E8` and `0x2CA9A0`): `basis` turns a normal into the light's frame (the game's `0x1DE6F80`) and `colours`
// holds the four light vectors the lit colour sums (`0x1E24700`; rows 0 to 2 the three lights' colours, row 3 the ambient), in the layout the skinning functions of `ui::skinColours` take.
#include <array>
#include <cstdint>

#include "core/vec4.h"

namespace kamata::view {

inline constexpr std::uint32_t kCinematicCharacterParts = 44;
inline constexpr std::uint32_t kCinematicPhaseWords = 16;

struct CinematicLight {
  core::Mat4 basis;
  core::Mat4 colours;
};

struct CinematicCharacterFacts {
  bool present = false;               // the shot has a character (a 3D shot of the character; the car shots have rigs only)
  std::uint8_t animation = 0;         // the rotation and translation tracks' index
  std::uint32_t frame = 0;            // the track's frame: the shot's counter
  std::int8_t keyAnimation = -1;      // the baked vertex-animation set (section 0x1A + this), -1 none
  bool hasPhases = false;             // the shot morphs the head between vertex-animation sets (`phases`: the game's table, 8 tick limits ending in -1, then 8 sections)
  std::array<std::int32_t, kCinematicPhaseWords> phases{};
  std::array<std::uint8_t, kCinematicCharacterParts> hidden{};   // 1: the part is not drawn
  bool extraPassesOff = false;        // the parts draw neither their reflection (environment) pass nor their prelude (the parts' `+0x86`)
  bool shadow = false;                // the character casts the shadow (`ui::shadowBoneMatrices`, `assets::` section 1's part)
  std::array<float, 3> placement{};   // where the character stands: the record's +0x1990, +0x1994, +0x1998 (the game's units: x times 16, y and z times -16)
  CinematicLight light;
  std::array<std::int8_t, 2> carAnimation{-1, -1};   // the animation indices of the two car rigs (-1: not in the shot)
};

}  // namespace kamata::view
