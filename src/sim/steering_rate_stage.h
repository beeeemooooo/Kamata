#pragma once
// The two entries of 0x20FFA8 that the steering response (steering_stage.h, 0x210F08) jumps into, over the car record: 0x210860 for the car's steering mode 0
// and 0x210958 for mode 1 (steering_rate.h has the arithmetic). Both move the car's angle rate (`rateBias`, +0x390) and target rate (`steerAngle`, +0x394)
// toward what the steering value asks and keep the mode's latch and the mode itself. The head of 0x20FFA8 (the pad's controls) is outside the tree.
//
// What a car's tuning record gives (the specification's, through the car's `corneringTuning` ref: its words are the specification's less 4 bytes) and the
// handling record's time constant are read when the original reads them, so they are callables: `timeConstant()` and `tuning()`. The aim of mode 1
// (0x211060, between the two halves: it reads the car) is the callee `aimAtNode(nodes)` and gives an angle. The constants are the game's floats (gp - 0x7AF8
// to gp - 0x7AB4).
#include <cstdint>

#include "sim/car_record.h"
#include "sim/constants/player.h"
#include "sim/steering_rate.h"

namespace kamata::sim {

// The words of a car's tuning record that the steering rate reads: the push response (the record's +0xC), the blend and the mix (+0x100, +0x104) and the
// steering response (+0x108).
struct SteeringRateTuning {
  float pushResponse, blend, mix, steeringResponse;
};

// The number of nodes ahead the aim of mode 1 is taken at.
inline constexpr std::int32_t kSteeringAimNodes = 2;

// 0x210860, mode 0. Returns the products the original forms (a denormal one is flushed by the processor and kept by plain float: arithmetic.md 3.6).
template <class TimeConstant>
RateFollowOutputs stepCarFollowRates(Car& car, float step, const SteeringRateConstants& constants, TimeConstant&& timeConstant) {
  const bool touching = car.motor != 0;
  const RateFollowInputs in{touching,         car.steeringValue,   car.rateBias,           car.steerAngle,
                            step,             touching ? timeConstant() : 0.0f, constants.targetDivisor, car.largePush,
                            car.pulseMode,    car.pulseLengthWord, car.speed,              constants.switchSpeed,
                            car.againstEdge != 0};
  const RateFollowOutputs out = followRates(in);
  car.rateBias = out.angleRate;
  car.steerAngle = out.targetRate;
  car.pulseMode = out.mode;
  car.pulseLengthWord = out.latch;
  return out;
}

// 0x210958, mode 1. The angle rate is stored before the aim is asked for, which reads the car.
template <class TimeConstant, class Tuning, class AimAtNode>
void stepCarDriveRates(Car& car, float step, const SteeringRateConstants& constants, TimeConstant&& timeConstant, Tuning&& tuning, AimAtNode&& aimAtNode) {
  float rate = car.rateBias;
  if (car.motor != 0) {
    rate = pullAngleRate(rate, {car.velocityBearing, car.steeringValue, step, timeConstant(), tuning().steeringResponse, constants.steeringRight,
                                constants.steeringLeft});
  }
  if (static_cast<std::int32_t>(car.wheelCounts.wheelsDown) >= 2) {
    rate = loadAngleRate(rate, {car.velocityBearing, step, tuning().pushResponse, car.load, constants.pushing, constants.idle});
  }
  car.rateBias = snapAngleRate(rate, step, constants.snap);
  const float aim = aimAtNode(kSteeringAimNodes);
  const std::int32_t wheelsDown = static_cast<std::int32_t>(car.wheelCounts.wheelsDown);
  const SteeringRateTuning grip = wheelsDown != 0 ? tuning() : SteeringRateTuning{};
  const AimedRatesResult aimed = aimedRates({car.velocityBearing, step, car.travelAngle, aim, wheelsDown, grip.pushResponse, grip.blend, grip.mix, car.ratio,
                                            constants.lateralCap, constants.lateralScale, constants.centre});
  car.steerAngle = aimed.targetRate;
  if (aimed.progress) car.progressBoost = *aimed.progress;
  if (settled({car.rateBias, car.velocityBearing, car.speed, car.magnitude, constants.settleScale, constants.settleSpeedFloor, car.largePush})) {
    car.pulseMode = 0;
    car.progressBoost = 1.0f;
  }
}

}  // namespace kamata::sim
