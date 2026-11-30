#pragma once
// Words of the game's data section that several functions read, addressed from the global pointer (`gp - offset`); named once here.
// A record kind of its own (docs/behaviour/simstate.md 7.6) replaces them when the race globals are mapped.
#include <cstdint>

#include "sim/constants/body.h"
#include "sim/steering_angle.h"
#include "thunk.h"

namespace kamata::v1::globals {

inline constexpr std::uint32_t kTimeStepFromGp = 0x590C;  // the length of a tick, a float

inline float timeStep(Call& call) { return call.readFloat(call.globalPointer() - kTimeStepFromGp); }

inline constexpr std::uint32_t kEdgeDampingFromGp = 0x7B3C;  // the first component of the velocity is scaled by it after a contact with the course's edge
inline float edgeDamping(Call& call) { return call.readFloat(call.globalPointer() - kEdgeDampingFromGp); }

// The word that holds the address of the work record the per-car functions use (the scratchpad, 0x70000000).
inline constexpr std::uint32_t kScratchPointerFromGp = 0x5928;

// The four dead zones of the wheel spin (gp - 0x7C10 .. gp - 0x7C04) and the speed floor, the two target limits and the full-scale angle of the
// steering angle (gp - 0x7BC0, gp - 0x7BBC, gp - 0x7BB8, gp - 0x7BB4). The wrap constants are core::wrapOnce's; the group at gp - 0x7A58 is
// read by the angle difference.
inline sim::WheelSpinConstants wheelSpinConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - 0x7C10), call.readFloat(gp - 0x7C0C), call.readFloat(gp - 0x7C08), call.readFloat(gp - 0x7C04)};
}
// The words the car pass turns the wheels' frames by (0x201540; gp - 0x7E58 .. gp - 0x7E44; constants/body.h). The reference reader of `GameConstants::wheelAim` was missing when
// PR #304 added the field and the loader's read (`src/load/game_constants_load.cpp`), so v1_load and v1_load_dumps compared the loader's five words with a zero the reader never set.
inline sim::WheelAimConstants wheelAimConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - 0x7E58), {call.readFloat(gp - 0x7E54), call.readFloat(gp - 0x7E50)}, {call.readFloat(gp - 0x7E4C), call.readFloat(gp - 0x7E44)}};
}
inline sim::ShadowFrameConstants shadowFrameConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - 0x7E64), call.readFloat(gp - 0x7E60), call.readFloat(gp - 0x7E5C), call.readFloat(gp - 0x7E3C)};
}
inline sim::SteeringAngleConstants steeringAngleConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - 0x7BC0), call.readFloat(gp - 0x7BBC), call.readFloat(gp - 0x7BB8), call.readFloat(gp - 0x7BB4)};
}

inline std::uint32_t scratchAddress(Call& call) { return call.readU32(call.globalPointer() - kScratchPointerFromGp); }

}  // namespace kamata::v1::globals
