#pragma once
// 0x206A18 over the records: a car's excursion while it is active (excursion.h has the arithmetic and the roles). The rear wheels at their limit
// throw a wheel particle each, which draws from the game's first random stream: the stage takes it by reference, and `particles` is the sink that
// owns the particle ring (behaviour/simstate.md 7.3.2):
//   particles.spawnWheelParticle(wheel, burst, random)   a particle from one of the car's wheels (0x209140)
#include <cstddef>
#include <cstdint>

#include "sim/car_record.h"
#include "sim/constants/effects.h"
#include "sim/course.h"
#include "sim/excursion.h"
#include "sim/random.h"
#include "sim/wheel.h"
#include "sim/world.h"

namespace kamata::sim {

template <class Particles>
void stepCarExcursion(Car& car, RandomStream& random, const ExcursionConstants& constants, const World& world, Particles& particles) {
  if (car.excursionActive == 0) return;
  ExcursionInputs in{};
  in.progress = car.progress;
  in.duration = car.duration;
  in.amount = car.amount;
  in.total = car.excursionTotal;
  in.timeStep = world.timeStep;
  in.nodeGap = ringDifference(static_cast<std::int32_t>(car.node), static_cast<std::int32_t>(car.excursionTarget), world.nodeCount);
  in.ascending = world.isReverse();
  in.speed = car.speed;
  in.speedFloor = constants.speedFloor;
  for (std::size_t i = 0; i < in.rearWheelAtLimit.size(); ++i) in.rearWheelAtLimit[i] = car.wheels[kFirstRearWheel + i].atLimit != 0;
  const ExcursionResult out = stepExcursion(in);
  car.excursionValue = out.value;
  car.progress = out.progress;
  for (std::size_t i = 0; i < out.throwFromRearWheel.size(); ++i)
    if (out.throwFromRearWheel[i]) particles.spawnWheelParticle(static_cast<int>(kFirstRearWheel + i), false, random);
  if (out.finished) {
    car.excursionActive = 0;
    car.excursionTotal = out.total;
  }
}

}  // namespace kamata::sim
