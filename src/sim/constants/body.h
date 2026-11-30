#pragma once
// The game's constants of the stages that move a car's body (docs/behaviour/simstate.md 7.6), from the data section: the forces on the body, the body step, the
// wheels meeting the ground and the orientation limits. The time step and the race's words (the game mode, the course's surface word, its direction, the
// slipstream and the rubber band) are the `World`'s (world.h).
#include <array>

#include "sim/body_torque.h"
#include "sim/car_motion.h"
#include "sim/car_resistance.h"
#include "sim/car_ground.h"
#include "sim/slipstream.h"

namespace kamata::sim {

// 0x202708: the slipstream, the catch-up boost, the drag and the rolling resistance, the landing's two additions, the torque's rounding and the angular
// damping.
struct BodyForcesConstants {
  SlipstreamConstants slipstream;
  CatchUpConstants catchUp;
  DragConstants drag;
  RollingConstants rolling;
  float landingLift;      // added to the acceleration upwards when the landing state asks
  float landingWheelAdd;  // added to the kept force of each wheel that is not at its limit
  float torqueFactor;     // the torque is rounded by it
  AngularDamping damping;
};

// 0x203560: the game's values the body step reads outside the car.
struct BodyStepConstants {
  float factor;                     // the rounded changes are scaled by it
  std::array<PullRange, 3> ranges;  // the pulls of the angular change
  float anglesLow, anglesHigh;      // the ends the angles about x and z are held between
  float forwardScale;               // of the forward vector
  float speedDivisor;
};

// 0x2086A0: the speed from which the wheels roughen and the roughness (the divisor of the car's random stream is the world's).
struct WheelsGroundConstants {
  float roughenSpeed;
  WheelRoughness roughness;
};

// 0x207570: the game's two limits the orientation step compares the absolute change against.
struct OrientationLimits {
  float first, second;
};

// 0x201540: the words the car pass turns the wheels' frames by (sim/wheel_aim.h says how).
struct WheelAimConstants {
  float pitch;         // gp - 0x7E58: the front pair's angle about x before the orientation step (-5 degrees)
  float frontRoll[2];  // gp - 0x7E54, - 0x7E50: the front wheels' roll before the step (-3, +3 degrees)
  float rearRoll[2];   // gp - 0x7E4C, - 0x7E44: the rear wheels' roll (+2, -2 degrees); the fixed pieces' words (gp - 0x7E48, - 0x7E40) equal them on the disc
};

// 0x201540: the words the car pass places the shadow's frame and sets its depth by (sim/shadow_frame.h says how; docs/behaviour/car-draw-passes.md 4.4).
struct ShadowFrameConstants {
  float mountDrop;       // gp - 0x7E64 (0x33280C): taken off wheel 0's mount height (0.03)
  float highClassDrop;   // gp - 0x7E60 (0x332810): the further drop of a class above 0xF (0.13)
  float classEDrop;      // gp - 0x7E5C (0x332814): the further drop of class 0xE (0.05)
  float depthLift;       // gp - 0x7E3C (0x332834): added to the car's ground height, the draw record's `+4`: the shadow's depth, and drawn only above zero (0.7)
};

}  // namespace kamata::sim
