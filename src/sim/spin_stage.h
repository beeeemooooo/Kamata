#pragma once
// 0x2078C8 over the records: the four wheel angles step with the car's drive, and the steering angle follows the steering value and the lateral
// value (steering_angle.h has the arithmetic). The record fields are named in docs/behaviour/car-fields.tsv.
#include <cstddef>
#include <cstdint>

#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/steering_angle.h"

namespace kamata::sim {

// `steeringMode` is the word the car's `spec` points into (its second word), `unitOfClass` the table of floats the car's class
// indexes (the unit a step is folded around), `dt` the length of a tick; the two constants records are the game's floats.
template <class UnitOfClass>
void stepWheelAngles(Car& car, const CarBody& body, std::int32_t steeringMode, float dt, const WheelSpinConstants& spinConstants,
                   const SteeringAngleConstants& steeringConstants, UnitOfClass unitOfClass) {
  WheelSpinInputs spin{};
  spin.mode = steeringMode;
  spin.engagement = car.engagement;
  spin.reverse = car.localVelocity.z;
  spin.firstStep = car.spinStep;
  spin.secondStep = car.drivenSpeed;
  spin.dt = dt;
  spin.unit = unitOfClass(body.carClass);
  spin.constants = spinConstants;
  WheelAngles angles{};
  for (std::size_t i = 0; i < car.wheels.size(); ++i) angles[i] = car.wheels[i].spinAngle;
  angles = spinWheels(spin, angles);
  for (std::size_t i = 0; i < car.wheels.size(); ++i) car.wheels[i].spinAngle = angles[i];

  const SteeringAngleInputs steer{car.speed, car.velocityBearing, car.steeringValue, car.steeringAngle, dt, steeringConstants};
  const SteeringAngleResult out = moveSteeringAngle(steer);
  car.steeringAngle = out.angle;
  car.reference = static_cast<std::uint32_t>(out.reference);
  car.wheels[0].steeringAngleWrapped = out.wrapped;
  car.wheels[1].steeringAngleWrapped = out.wrapped;
}

}  // namespace kamata::sim
