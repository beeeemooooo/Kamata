#pragma once
// setUpPulse on a car in guest memory (0x204DB8), for the thunk of 0x204DB8 and for the callee that particle_env.h hands to
// pulse_target_stage.h (0x205D38); the avoidance and the chase call the stage directly. Transitional (the debt register): it goes with the K1 gate.
#include "car_io.h"
#include "driver_globals.h"
#include "globals_fields.h"
#include "sim/pulse_stage.h"

namespace kamata::v1 {

// sim::setUpCarPulse on the car at `car` with the kind `kind`; the car is read after the caller's own writes and stored before it goes on.
inline void setUpPulseOnCar(Call& call, std::uint32_t car, std::int32_t kind) {
  CarInFlight f(call, car);
  sim::setUpCarPulse(f.car(), kind, globals::timeStep(call), [&](std::int32_t node) { return globals::laneEntry(call, node); });
  f.flush();
}

}  // namespace kamata::v1
