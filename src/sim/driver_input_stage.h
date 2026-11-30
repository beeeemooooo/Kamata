#pragma once
// 0x206C98 over the car record: the pad word a computer-driven car gives itself (driver_input.h has the arithmetic). It reads the car's place against its
// limit (`scaledTurn` against `negativeScale`, the limit the steering tuning leaves there), its speed, the driver mode and the restart word, and keeps its
// pad word (`padWord`) and brake counter (`brakeCounter`). When the result says so the swerve planner (0x206898, swerve_stage.h) runs on the same car: a
// converted child over the same record, called directly (simstate 7.3.3).
#include <cstdint>

#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/constants/driver.h"
#include "sim/driver_input.h"
#include "sim/swerve_stage.h"
#include "sim/world.h"

namespace kamata::sim {

// Returns false when the swerve planner took break 7 (a course of no nodes); the pad word and the counter are then not stored, as in the original, where
// the planner runs before the stores.
template <class LookAheadOf, class NodeLength, class NodeAngle>
bool stepCarDriverInput(Car& car, const CarBody& body, const DriverInputConstants& constants, const World& world, LookAheadOf lookAheadOf, NodeLength nodeLength, NodeAngle nodeAngle) {
  const DriverInputState state{car.padWord, static_cast<std::int32_t>(car.brakeCounter)};
  const DriverInputs in{car.scaledTurn,
                        car.negativeScale,
                        car.speed,
                        static_cast<std::int32_t>(car.driverMode),
                        car.restart != 0,
                        constants.brakeAboveSpeed,
                        constants.slowSpeed,
                        constants.slowOffset,
                        constants.slowScale};
  const DriverInputResult out = updateDriverInput(state, in);
  if (out.runSwervePlanner && !stepCarSwerve(car, body, constants.swerve, world, lookAheadOf, nodeLength, nodeAngle)) return false;
  car.padWord = out.state.padWord;
  car.brakeCounter = static_cast<std::uint32_t>(out.state.brakeCounter);
  return true;
}

}  // namespace kamata::sim
