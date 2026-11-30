#pragma once
// 0x211178 (the throttle of a car from its pad word) and 0x211268 (the brake and the force it adds) over the car record: input_ramp.h and
// brake_force.h have the arithmetic. The fields are named in docs/behaviour/car-fields.tsv and its fragment d-pedals.tsv.
#include <cstdint>

#include "sim/brake_force.h"
#include "sim/car_record.h"
#include "sim/engine_data_record.h"
#include "sim/constants/drivetrain.h"
#include "sim/input_ramp.h"
#include "sim/world.h"

namespace kamata::sim {

// The throttle ramp and output of the car; the shift state is the mode (a shift in progress changes what the pedal does).
inline void stepCarThrottle(Car& car, std::uint16_t pad, const ThrottleConstants& constants, const World& world) {
  const InputRampResult out = updateInputRamp({car.load, car.clutch}, pad, static_cast<std::int32_t>(car.shiftState), world.timeStep,
                                              constants.riseDivisor, constants.fallDivisor);
  car.throttleTarget = out.target;
  car.load = out.state.ramp;
  car.clutch = out.state.output;
}

// The brake ramp and, while the car has wheels down (the flag), the force it adds to the car's side force. The gain is the engine data's.
inline void stepCarBrakeForce(Car& car, const EngineData& engine, std::uint16_t pad, const BrakeForceConstants& constants, const World& world) {
  const bool active = car.wheelCounts.wheelsDown != 0;
  BrakeForceInputs in{};
  in.pad = pad;
  in.active = active;
  in.signal = car.speed;
  in.gain = engine.brakeGain;  // the kernel uses it only while the force is enabled
  in.reverse = car.localVelocity.z;
  const BrakeForceResult out = updateBrakeForce({car.brakeRamp, car.sideForce.z}, world.timeStep, constants, in);
  car.brakeTarget = out.target;
  car.brakeRamp = out.state.ramp;
  if (!out.active) return;
  car.brakeForce = out.force;
  car.sideForce.z = out.state.total;
}

}  // namespace kamata::sim
