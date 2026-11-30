#include "ui/cinematic/car_rig.h"

#include <span>

namespace kamata::ui {

std::vector<core::Mat4> carRigBones(const CarRigPlan& rig, std::uint32_t animation, std::uint32_t counter) {
  if (animation >= rig.animations.size()) return {};
  const RigAnimation& a = rig.animations[animation];
  if (a.frames == 0 || a.bones == 0 || a.angles.size() != std::size_t{a.frames} * a.bones || a.offsets.size() != std::size_t{a.frames} * a.entries) return {};
  const std::uint32_t frame = counter % a.frames;
  CharacterFrame f;
  f.angles = std::span<const std::array<std::int16_t, 3>>(a.angles).subspan(std::size_t{frame} * a.bones, a.bones);
  f.offsets = std::span<const std::array<float, 4>>(a.offsets).subspan(std::size_t{frame} * a.entries, a.entries);
  return evaluateBones(rig.skeleton, f, characterPlacement({0.0f, 0.0f, 0.0f, 0.0f}));
}

core::Vec4 carRigBonePosition(const CarRigPlan& rig, std::uint32_t animation, std::uint32_t counter, std::uint32_t bone) {
  const std::vector<core::Mat4> matrices = carRigBones(rig, animation, counter);
  if (bone >= matrices.size()) return {};
  return matrices[bone].row[3];
}

}  // namespace kamata::ui
