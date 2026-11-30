#pragma once
// The game's constants of the player's stages (docs/behaviour/simstate.md 7.6): the player's sound (the over-rev mark's scale and the excursion's three floats),
// the flags, the pad's vibration, the steering's rates and the words of the player's step.
#include "sim/constants/course.h"
#include "sim/excursion.h"
#include "sim/steering_rate.h"
#include "sim/wheel_rumble.h"

namespace kamata::sim {

// 0x216CC8. The course's node count (not the key ring) is the `World`'s.
struct PlayerSoundConstants {
  float overRevScale;
  MarkConstants excursion;
};

// 0x203DF0: the thresholds of the car's level and speed for the player's flags.
struct PlayerFlagsSetup {
  float levelThreshold, speedThreshold;
};

// 0x2115E0: the game's constants the car's vibration reads (the data section's floats).
struct PadVibrationTuning {
  float scaleMode0, scaleMode1;  // the steering's weight in the car's mode 0 and mode 1
  float signalThreshold;         // a signal below this gives the strongest output
};

// 0x210860 and 0x210958: the game's floats the steering's rate entries read (gp - 0x7AF8 to gp - 0x7AB4).
struct SteeringRateConstants {
  float targetDivisor, switchSpeed;         // mode 0: gp - 0x7AF8, gp - 0x7AF4
  PullScales steeringRight, steeringLeft;  // mode 1: gp - 0x7AF0, -0x7AEC and -0x7AE8, -0x7AE4
  LateralWindow pushing, idle;              // gp - 0x7AE0, -0x7ADC and -0x7AD8, -0x7AD4
  SnapScales snap;                          // gp - 0x7AD0, -0x7ACC, -0x7AC8
  float lateralCap, lateralScale, centre;   // gp - 0x7AC4, -0x7AC0, -0x7ABC
  float settleScale, settleSpeedFloor;      // gp - 0x7AB8, -0x7AB4
};

// The words of the player's step (0x211778 and what it calls): the pedals' and the engine's are `GameConstants::drivetrain`'s (the same words the computer
// driver's drivetrain reads), the time step is `World::timeStep`; the course's direction and node count are the world's.
struct PlayerStepConstants {
  float forceLimitScale = 0;            // 0x210E70
  PadVibrationTuning vibration{};       // 0x2115E0
  RumbleLimits rumble{};                // 0x204018 (first entry)
  float autopilotWidthScale = 0;        // 0x211388
  SteeringRateConstants steeringRate{}; // 0x210860, 0x210958
  float locateCeiling = 0;              // 0x20ACE8 (the ground below a point): the largest float the nearest sample must beat; the walk's is `GameConstants::locate`
  CellConstants cell{};                 // 0x20A270 (through 0x20ACE8)
};

}  // namespace kamata::sim
