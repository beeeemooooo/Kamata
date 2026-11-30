#pragma once
// How a source sounds from a listener (0x2A1748; docs/behaviour/car-sound.md 2, slice Q3c-2): the pan, the distance, the angles and the pitch step of the Doppler shift
// made from the two places and their velocities. A pure function of values; the game's data constants (the wraps, the caps, the factors) are a struct (car_sound_constants.h),
// and the table of pitch steps is a span of the game's 512 words; `load::loadCarSoundData` reads both from the executable. The roles are assumed from the arithmetic.
#include <cstdint>
#include <span>

#include "core/atan_polynomial.h"
#include "core/convert.h"
#include "core/vec4.h"
#include "sim/car_sound_constants.h"
#include "sim/sound_space.h"

namespace kamata::sim {

// One end of the hearing: where it is, and its velocity [assumed: metres a second; its inner product with the direction between them is capped near the speed of sound].
struct HearingEnd {
  core::Vec4 position, velocity;
};

inline constexpr float kSpeedOfSound = 340.0f;
inline constexpr float kNoShiftStep = 256.0f;  // the table's middle: the step of a ratio of one
inline constexpr float kLowerSteps = 10.0f;    // the lower side's steps are ten times its factor's

struct Hearing {
  bool coincident;         // the two places are one place in the ground plane (the function's result): the heading is the view itself
  std::int32_t pan;        // a byte: the view delta in 255 steps of a turn, plus 0x40
  float viewDelta;         // the heading of the listener from the source, less the view, from -pi to pi (the caller's pointer, when it gives one)
  float elevation;         // the angle of the height difference over the ground distance, plus the caller's offset, wrapped to from -pi to pi (likewise)
  float distance;          // the square root of the squared separation
  float relativeSpeed;     // the source's capped speed along the direction between them less the listener's (the caller's pointer, when it gives one)
  std::int32_t pitchStep;  // the table's word for the Doppler ratio: 256 steps is no shift
};

// 0x2A1748: `listener` and `source` are a0 with a1 and a2 with a3; `view` is the listener's angle and `elevationOffset` is added to the elevation. The direction is from
// the source to the listener (the listener's position less the source's). The heading's `sqrtf` fallback after the ground distance (0x2A1748 asks whether the root is not
// a number) is not ported (behaviour/arithmetic.md 6.10).
inline Hearing hearSource(const HearingEnd& listener, const HearingEnd& source, float view, float elevationOffset, const HearingConstants& k,
                          std::span<const std::int32_t, kPitchStepCount> pitchSteps) {
  Hearing h{};
  const float dx = listener.position.x - source.position.x, dz = listener.position.z - source.position.z;
  const float dy = listener.position.y - source.position.y;
  h.coincident = dx == 0.0f && dz == 0.0f;
  const float delta = viewDelta(view, listener.position, source.position,  // the direction's heading: the listener's place from the source's
                                k.heading, k.panWrapUp, k.panLimit);
  h.pan = panByte(delta, k.panTurn);
  h.viewDelta = k.deltaLimit < delta ? delta - k.panTurn : delta;

  float elevation = core::polynomialArctangent2(dy, core::horizontalLength(dx, dz)) + elevationOffset;
  h.elevation = k.elevationLimit < elevation ? elevation - k.elevationWrapDown : (elevation < k.elevationFloor ? elevation + k.elevationWrapUp : elevation);

  h.distance = core::squareRootOfMagnitude((dx * dx + dy * dy) + dz * dz);
  const core::Vec4 direction = core::normalize({dx, dy, dz, 1.0f});
  const float listenerPart = core::innerProduct(listener.velocity, direction);
  const float sourcePart = core::innerProduct(source.velocity, direction);
  const float listenerSpeed = listenerPart < k.listenerSpeedCap ? listenerPart : k.listenerSpeedCap;
  const float sourceSpeed = sourcePart < k.sourceSpeedCap ? sourcePart : k.sourceSpeedCap;
  h.relativeSpeed = sourceSpeed - listenerSpeed;

  const float ratio = (kSpeedOfSound - listenerSpeed) / (kSpeedOfSound - sourceSpeed);
  const float step = ratio < 1.0f ? (-(1.0f - ratio) * k.lowerFactor) * kLowerSteps + kNoShiftStep : (ratio - 1.0f) * k.higherFactor + kNoShiftStep;
  std::int32_t index = core::softFloatToInt32(step);
  if (index < 0) index = 0;
  if (index >= static_cast<std::int32_t>(kPitchStepCount)) index = kPitchStepCount - 1;
  h.pitchStep = pitchSteps[static_cast<std::size_t>(index)];
  return h;
}

}  // namespace kamata::sim
