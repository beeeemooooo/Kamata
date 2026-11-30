#pragma once
// Two stages that the pushes of 0x204A80 (lateral_push.h) and 0x2023E0 (cornering_push.h) have in common. Pure functions of values.

namespace kamata::sim {

inline constexpr float kSlowBelow = 10.0f;  // a car slower than this pushes less (an immediate of the instructions)

// A value from `at` up is taken from `from` (a bearing folded back into its range).
inline float foldAbove(float value, float at, float from) { return at <= value ? from - value : value; }

// A slow car pushes less, by its speed times `scale`.
inline float slowedPush(float push, float speed, float scale) { return speed < kSlowBelow ? push * (speed * scale) : push; }

}  // namespace kamata::sim
