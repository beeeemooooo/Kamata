#pragma once
// The frame and depth of a car's shadow (the car pass `0x201540`: the draw record's `+4` and the matrix at its `+0x50`, `0x1DE1200`, which the shadow's matrices `0x223E98` read; docs/behaviour/car-draw-passes.md 4.4):
// the identity turned about z by the roll and about x by the pitch the four suspensions' travels make, then moved down (the game's y runs down) to the rear wheels' height, all in the body's frame (the draw
// record's matrix carries it). So the shadow's cap lies in the plane of the wheels' contact with the road, not in the body's plane: a body that rolls or pitches on its springs does not tilt its shadow into
// the road (playtest 6). The depth is the car's ground height plus a word: `0x223E98` moves the frame's translation that far (times the position scale) straight down in the world for the volume's end, and
// the car draw draws no shadow when it is not above zero.
#include <concepts>
#include <cstdint>

#include "core/atan_table.h"
#include "sim/constants/body.h"
#include "sim/wheel_body_record.h"
#include "sim/wheel_record.h"

namespace kamata::sim {

struct ShadowFrame {
  float roll = 0.0f;    // the turn about the body's z axis (as `0x2CA5E0` takes it)
  float pitch = 0.0f;   // then about its x axis (`0x2CA680`)
  float drop = 0.0f;    // then the move along y, in the mesh's units
  float depth = 0.0f;   // the draw record's `+4`: no shadow unless it is above zero
  float endDrop = 0.0f; // how far below the cap the volume ends, straight down in the world: `0x223E98`'s depth times 16
};

// `0x223E98`'s factor of the depth (an immediate of the code, `lui 0x4180`: 16.0).
inline constexpr float kShadowDepthScale = 16.0f;

// `wheels` and `bodies` in the simulation's wheel order (0 and 1 the front pair, 0 and 2 one side), `carClass` the car's class word (`+0x4B4`, compared signed as the game's `slti` does),
// `groundHeight` the car's `+0xC48`, `positionScale` the game's 16 (`GameConstants::positionScale`, `0x334D60`), `table` the arctangent table (`0x2118B8`).
template <class Table>
  requires std::invocable<Table, std::int32_t>
ShadowFrame shadowFrame(const Wheels& wheels, const WheelBodies& bodies, std::uint32_t carClass, float groundHeight, const ShadowFrameConstants& constants, float positionScale, Table table) {
  const float t0 = wheels[0].suspension.travel, t1 = wheels[1].suspension.travel, t2 = wheels[2].suspension.travel, t3 = wheels[3].suspension.travel;
  const float across = (t0 + t2 - (t1 + t3)) * 0.5f;   // one side's travel less the other's
  const float along = (t0 + t1 - (t2 + t3)) * 0.5f;    // the front pair's less the rear pair's
  const auto signedClass = static_cast<std::int32_t>(carClass);
  ShadowFrame frame;
  frame.roll = -core::atan2FromTable(across, wheels[1].anchor.x - wheels[0].anchor.x, table);
  frame.pitch = -core::atan2FromTable(along, wheels[0].anchor.z - wheels[2].anchor.z, table);
  frame.drop = ((t2 + t3) * 0.5f + (bodies[0].mount.y - constants.mountDrop)) * positionScale;
  if (signedClass > 0xF) frame.drop = frame.drop - positionScale * constants.highClassDrop;
  if (signedClass == 0xE) frame.drop = frame.drop - positionScale * constants.classEDrop;
  frame.depth = groundHeight + constants.depthLift;
  frame.endDrop = frame.depth * kShadowDepthScale;
  return frame;
}

}  // namespace kamata::sim
