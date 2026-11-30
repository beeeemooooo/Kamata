#pragma once
// The game's constants of the computer driver's stages (docs/behaviour/simstate.md 7.6), from the data section: the lane planning, the throttle rules and the
// swerve planner, the aim and its follow, the avoidance, the chase, the cars that approach, and the pulse target. The race's words (the mode, the leader, the
// lap threshold), the course's size and direction and the time step are the `World`'s (world.h).
#include "sim/course_aim.h"

namespace kamata::sim {

// 0x205FE8: the gap the two soonest values start at and the scale of the draw (the divisor of the fractions is the world's).
struct LanePlanGlobals {
  float startingGap;
  float drawScale;
};

// 0x206898: the two floats of the swerve planner's random draws (the divisor of the fractions is the world's).
struct SwerveConstants {
  float amountScale, amountOffset;
};

// 0x206C98: the game's four floats of the throttle rules and the swerve planner's words.
struct DriverInputConstants {
  float brakeAboveSpeed, slowSpeed, slowOffset, slowScale;
  SwerveConstants swerve;
};

// 0x204728: the scale of the lane shifts.
struct AimConstants {
  float shiftScale;
};

// 0x207060: the aim's and the constants of the tracked angle's follow.
struct FollowAimConstants {
  AimConstants aim;
  FollowConstants follow;
};

// 0x205798: the game's two scales (the first for the cars ahead, the second for those behind).
struct AvoidGlobals {
  float firstScale, secondScale;
};

// 0x205AF0: the two floats of the chase.
struct ChaseConstants {
  float openingThreshold, nearSpeed;
};

// 0x204F90: the lead before any car sets it, the time the two soonest start from, and the scales of the weights and of the car's speed.
struct ApproachConstants {
  float leadStart, soonestStart, weightScale, speedScale;
};

// 0x205D38: the thresholds of the pulse target's latch and its two targets (the second target while the latch is clear and while it is set).
struct PulseTargetSetup {
  float latchOn, latchOff;
  float targetFree, targetLatched;
};

}  // namespace kamata::sim
