#pragma once
// The lanes of the course (0x204C68, 0x204D20): where a car is across the track as a fraction of the room it has on its side. The roles are assumed from the
// arithmetic; the names say what each value does in it. Pure functions of values; where the values live is in
// tests/v1/thunks and docs/behaviour/fields-car.md.

namespace kamata::sim {

// The room a lane gives a car on each side of its centre (the course's lane table, which is not part of the car).
struct LaneEntry {
  float center;
  float left;
  float right;
};

// The room the course gives on each side of a node: on the side of a negative or of a positive sideways value.
struct NodeRoom {
  float negative, positive;
};

// The room a car keeps from each edge of the track.
inline constexpr float kEdgeMargin = 2.0f;

// 0x204C68: the car's `lateral` position across a lane with the given centre and the room to its left and right, as a fraction
// of that room in [-1, 1]; a fraction on the wrong side of the centre counts as zero.
inline float lanePosition(float lateral, float center, float left, float right) {
  const float offset = lateral - center;
  float fraction;
  if (offset < 0.0f) {
    fraction = offset / (left - kEdgeMargin);
    if (fraction < -1.0f) fraction = -1.0f;
    if (0.0f < fraction) fraction = 0.0f;
  } else {
    fraction = offset / (right - kEdgeMargin);
    if (1.0f < fraction) fraction = 1.0f;
    if (fraction < 0.0f) fraction = 0.0f;
  }
  return fraction;
}

// 0x204D20: a lateral offset as a fraction of the room on its side of a course node (minus the margin); a node with no room gives
// plus or minus 1.
inline float nodeFraction(float offset, float left, float right) {
  const float room = (0.0f <= offset ? right : left) - kEdgeMargin;
  if (0.0f < room) return offset / room;
  return 0.0f <= offset ? 1.0f : -1.0f;
}

}  // namespace kamata::sim
