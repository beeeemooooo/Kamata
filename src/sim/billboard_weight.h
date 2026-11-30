#pragma once
// The weight the course's billboard program blends the two colours of a tree by (0x21B348; docs/behaviour/course-draw-passes.md 8.2): how far the camera's heading is from the course's own
// angle, as a fraction of half a turn. 0 when the camera looks along that angle, 1 when it looks against it. The game writes it each field to the vector unit; Kamata carries it in the view
// facts (`view::BillboardFacts`). The angle is one of two words of the executable, picked by the course's key (0x21B708: `0x334DA4` modulo 3, a course whose key divides by 3 takes the second).
namespace kamata::sim {

// The words of the executable's data section the weight reads (`load::loadBillboardTint` fills them): the turn and the half turn (`gp - 0x791C`, `gp - 0x7918`, and the second turn at `gp - 0x7914`) and the course's angle,
// the one of the two (`gp - 0x7910`, `gp - 0x790C`) its key picks. An unfilled tint (all 0) gives weight 0.
struct BillboardTint {
  float fullTurn = 0;       // 2 pi
  float halfTurn = 0;       // pi
  float courseAngle = 0;    // radians
};

// The port of 0x21B348's arithmetic, in the game's order: the heading (the camera's `angles.y`, the word 0x1DE0E14) is brought to 0 to 2 pi by adding a turn to a negative one, the distance to the course's angle
// is taken as the difference with the larger first, a distance over half a turn is taken from the turn, and the result is divided by half a turn.
inline float billboardWeight(const BillboardTint& tint, float heading) {
  if (tint.halfTurn <= 0.0f) return 0.0f;   // ours: an unfilled tint (the game's words are never 0), so that the division is never by zero
  if (heading < 0.0f) heading = heading + tint.fullTurn;
  float distance = heading < tint.courseAngle ? tint.courseAngle - heading : heading - tint.courseAngle;
  if (tint.halfTurn < distance) distance = tint.fullTurn - distance;
  return distance / tint.halfTurn;
}

}  // namespace kamata::sim
