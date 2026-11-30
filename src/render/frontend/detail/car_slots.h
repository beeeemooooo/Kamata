#pragma once
// The frames a car's parts sit in, as slots (the car, four spinning wheels, four fixed pieces, the extra pieces' hinges), and the world matrix of a part's frame. Internal to the frontend: the car draws and the
// ray-tracing instances (`rt_instances.cpp`) place a part by the same rule.
#include <cstddef>

#include "render/frontend/detail/car_frames.h"
#include "render/frontend/detail/matrix.h"
#include "render/frontend/scene.h"

namespace kamata::render::detail {

inline constexpr std::size_t kWheelFrames = 4, kFirstSpinningSlot = 1, kFirstFixedSlot = kFirstSpinningSlot + kWheelFrames, kFirstHingeSlot = kFirstFixedSlot + kWheelFrames;
inline constexpr std::size_t kCarFrames = kFirstHingeSlot + kCarHinges;

inline std::size_t transformSlot(CarFrame frame, unsigned frameIndex) {
  switch (frame) {
    case CarFrame::Car: return 0;
    case CarFrame::SpinningWheel: return kFirstSpinningSlot + frameIndex;
    case CarFrame::FixedWheel: return kFirstFixedSlot + frameIndex;
    case CarFrame::ExtraPiece: return kFirstHingeSlot + frameIndex;
  }
  return 0;
}

// The world matrix a part is drawn with: its frame's, or for an extra piece the car's own frame turned at the piece's hinge (the scene gives a part `CarFrame::ExtraPiece` only with a hinge of the car's: `placeOf`).
inline core::Mat4 partWorld(const view::CarFacts& car, const SceneCar& sceneCar, CarFrame frame, unsigned frameIndex) {
  if (frame != CarFrame::ExtraPiece) return frameWorld(car, frame, frameIndex);
  return extraPieceWorld(frameWorld(car, CarFrame::Car, 0), sceneCar.hinges[frameIndex], car.extra);
}
inline core::Mat4 partWorld(const view::CarFacts& car, const SceneCar& sceneCar, const SceneCarPart& part) { return partWorld(car, sceneCar, part.frame, part.frameIndex); }

}  // namespace kamata::render::detail
