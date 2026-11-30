#pragma once
// A value kept inside a range by one turn, as the game does it for its angles. Pure function.

namespace kamata::sim {

// Above `high` a value loses `highBy`, else below `low` it gains `lowBy`.
struct WrapBounds {
  float high, highBy, low, lowBy;
};

inline float wrapBy(float value, const WrapBounds& bounds) {
  if (bounds.high < value) return value - bounds.highBy;
  if (value < bounds.low) return value + bounds.lowBy;
  return value;
}

}  // namespace kamata::sim
