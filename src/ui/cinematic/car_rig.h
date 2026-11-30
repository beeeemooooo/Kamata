#pragma once
// The cinematic's car rigs (docs/formats/CINEMATIC.md 5.3, 7.5): the ten-bone skeleton `0x230CC0` evaluates for the cars of the shots that draw them, and the point of it that the shots' effects read. A rig is a skeleton and an
// animation (a track of frames of angles and of translation vectors); the frame of a tick is the shot's counter. Plain data owned by this layer, converted once from what `assets` read.
#include <array>
#include <cstdint>
#include <vector>

#include "core/vec4.h"
#include "ui/cinematic/character_rig.h"

namespace kamata::ui {

struct RigAnimation {
  std::uint32_t bones = 0, frames = 0;
  std::vector<std::array<std::int16_t, 3>> angles;   // frames * bones, frame-major
  std::uint32_t entries = 0;
  std::vector<std::array<float, 4>> offsets;         // frames * entries, frame-major
};

struct CarRigPlan {
  CharacterSkeleton skeleton;
  std::vector<RigAnimation> animations;
};

// The bone the shots' particles are made at: the record's `+0x2870` is the translation row of bone 9's skin matrix (`0x1AF0 + 9 * 0x170 + 0x90`).
inline constexpr std::uint32_t kRigEmitterBone = 9;

// The skin matrices of the rig's ten bones (`0x230CC0` after its placement step, the game's `+0x1B50` of each bone record, the words `0x235BA8` copies into `0x1DE65B0` and `0x1DE6840`) for the shot's counter `counter` (wrapped at
// the track's end). Empty when the animation, the frame or the skeleton does not match.
std::vector<core::Mat4> carRigBones(const CarRigPlan& rig, std::uint32_t animation, std::uint32_t counter);

// The world position (the translation row of the skin matrix, with no placement) of `bone` of the rig's `animation` at the shot's counter `counter` (the frame `0x230CC0` reads: the counter, wrapped at the track's end).
// A zero vector when the animation, the frame or the bone does not exist.
core::Vec4 carRigBonePosition(const CarRigPlan& rig, std::uint32_t animation, std::uint32_t counter, std::uint32_t bone);

}  // namespace kamata::ui
