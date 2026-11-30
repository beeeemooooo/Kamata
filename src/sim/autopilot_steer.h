#pragma once
// The autopilot's steering byte (0x211388): the angle from the car to a point on the course, brought to the pad's steering byte. The
// angle is limited to a quarter of a turn either way, scaled to 127 times four (a quarter turn gives exactly 127), and its sign says which
// way: a positive angle gives a byte of zero or below, a negative or zero one a byte of zero or above. A byte that is on the
// other side of zero is set to zero instead (the pad passes through the middle first). Roles assumed from the arithmetic. A pure function of values; the car's and the pad's records are in
// src/sim/autopilot_stage.h (stepCarAutopilot) and docs/behaviour/fields-car.md.
#include <cstdint>

#include "core/angle.h"
#include "core/convert.h"
#include "sim/course_aim.h"

namespace kamata::sim {

inline constexpr std::int32_t kAutopilotLookAhead = 18;  // the autopilot aims at the node this many steps from the car's
inline constexpr float kAutopilotAngleLimit = 0.25f;
inline constexpr float kAutopilotByteRange = 127.0f;
inline constexpr float kAutopilotByteGain = 4.0f;

// The pad word's flag bits that every update clears (bits 11 to 13 of the halfword the byte is the low half of).
inline constexpr std::uint16_t kAutopilotPadKeep = 0xC7FF;

// The angle held to the limit; a NaN stays as it is.
inline float limitedAutopilotAngle(float angle) {
  const float magnitude = angle < 0.0f ? -angle : angle;
  if (kAutopilotAngleLimit < magnitude) return 0.0f < angle ? kAutopilotAngleLimit : -kAutopilotAngleLimit;
  return angle;
}

// The steering byte for `angle` (the angle to the point, taken from the car's own) when the byte now is `current` (a signed value).
inline std::int8_t autopilotSteeringByte(float angle, std::int8_t current) {
  const float limited = limitedAutopilotAngle(angle);
  if (0.0f < limited) {
    if (0 < current) return 0;
    return static_cast<std::int8_t>(core::softFloatToInt32((limited * -kAutopilotByteRange) * kAutopilotByteGain));
  }
  if (current < 0) return 0;
  const float magnitude = limited < 0.0f ? -limited : limited;
  return static_cast<std::int8_t>(core::softFloatToInt32((magnitude * kAutopilotByteRange) * kAutopilotByteGain));
}

// 0x211388 (with 0x211060 and 0x211C68 inlined): the aim at the node `kAutopilotLookAhead` steps ahead (the caller reads its inputs
// for that node), the car's sideways value scaled by `widthScale` while it aims, the angle taken from the car's own, and the byte.
template <class Table, class GroundAt>
std::int8_t autopilotSteering(NodeAimInputs aim, float widthScale, float carAngle, std::int8_t current, Table table, GroundAt groundAt) {
  aim.width = aim.width * widthScale;
  const AimAhead aimed = aimAtNode(aim, table, groundAt);
  return autopilotSteeringByte(core::angleDifference(aimed.angle, carAngle), current);
}

inline std::uint16_t clearAutopilotPadFlags(std::uint16_t padWord) { return static_cast<std::uint16_t>(padWord & kAutopilotPadKeep); }

}  // namespace kamata::sim
