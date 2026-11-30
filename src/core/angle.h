#pragma once
// Angles in radians as the game keeps them (plan 6.1). The constants are the game's own float values, read from its
// data (pi, 2 pi: 0x40490FDB and 0x40C90FDB), not recomputed.
#include <bit>

namespace kamata::core {

inline constexpr float kPi = std::bit_cast<float>(0x40490FDBu);
inline constexpr float kHalfPi = std::bit_cast<float>(0x3FC90FDBu);
inline constexpr float kTwoPi = std::bit_cast<float>(0x40C90FDBu);

// 0x211C68: the difference a - b brought back into [-pi, pi] by one turn: a result above pi loses 2 pi, one below -pi gains
// it. One correction only; inputs more than a turn apart stay out of range, as in the original.
inline float wrapOnce(float angle) {
  if (kPi < angle) return angle - kTwoPi;
  if (angle < -kPi) return angle + kTwoPi;
  return angle;
}

inline float angleDifference(float a, float b) { return wrapOnce(a - b); }

// The arithmetic of 0x20C790: the angle `t` of the way from `from` to `to` along the shorter way round, brought back into
// [-pi, pi] by one turn.
inline float interpolateAngle(float from, float to, float t) { return wrapOnce(angleDifference(to, from) * t + from); }

}  // namespace kamata::core
