#pragma once
// A wheel of a car (docs/behaviour/fields-wheel.md): the fields of the original's wheel record that the update tree touches, with the names of
// that table. The wheel's constants are its `WheelBody`. The members are what the game keeps; where each sits in the game's record is the field map in
// tests/v1/thunks/wheel_map.h (the loader and the thunks know it; `src` does not). Plain values, copied with `=`.
#include <array>
#include <cstdint>

#include "core/vec4.h"
#include "sim/wheel.h"

namespace kamata::sim {

// The suspension's state: set from the car's geometry at the creation, then moved by the travel step and the spring and damper step. Its constants (the
// mount, the travel, the spring rate, the dampers, the lever ratio) are `WheelBody`'s (wheel_body_record.h).
struct WheelSuspension {
  float travel;             // clamped to [0, travelMax], held at travelLimit
  float previousTravel;     // the travel before this tick, raised to the new one when it rose
  float travelRateChange;
  float travelRate;
  float damperForce;
  float travelForce;        // -(springForce * leverRatio)
  float velocity;           // cleared at a limit
  float travelLimit;
  float lag;                // travelLimit + (previous - travel)
  float raiseValue;         // the previous travel follows an increase only when this is not negative
  float totalForce;         // spring + damper
  float springForce;
};

struct Wheel {
  float rideValue;          // what the wheel keeps after the spring code: its mount's height and travel, the car's bias and scale (car_ground.h)
  core::Vec4 anchor;        // the mount with the travel added to y, w = 1
  core::Vec4 anchorWorld;   // the anchor through the car's matrix
  core::Vec4 spreadInput;   // turned by the spread frame into spreadTurned
  core::Vec4 spreadTurned;
  core::Vec4 spreadForce;   // the car's direction times this wheel's share
  core::Vec4 spreadSettled;
  core::Vec4 spreadKept;    // the settled force, zero when the wheel is not in contact; its y lane is also where the spring and damper
                            // step publishes its total while the wheel is at its limit (the same bytes in the original's record)
  std::uint32_t atLimit;    // 1 or 0; read as "in contact" by the spread and the spring and damper step (assumed role)
  std::int32_t contact;     // nonzero: the wheel touches (a wheel particle is kind 1)
  core::Vec4 point;         // a point the car attitude sums over the four wheels
  core::Mat4 frameFrom;     // the slope frame back (placed by the wheel's course lookup)
  core::Mat4 frameTo;       // the slope frame
  core::Vec4 mountWorld;    // the mount through the car's matrix
  float bearing, incline;   // of the slope of the course under the wheel (wheel_placement.h)
  float spinAngle;          // the wheel's angle, wrapped once each tick
  float steeringAngleWrapped;  // the car's steering angle wrapped once (the front wheels)
  WheelSuspension suspension;
};

using Wheels = std::array<Wheel, kWheelCount>;

// The two counts of the car that the travel step raises, a part of the car's block (the car record will hold them as a member): wheels that
// were held at the floor this tick, and wheels at their limit (the second is read elsewhere as the car's count of wheels down).
struct CarWheelCounts {
  std::uint32_t floorHits;
  std::uint32_t wheelsDown;
};

}  // namespace kamata::sim
