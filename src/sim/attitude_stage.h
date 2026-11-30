#pragma once
// 0x203398 over the records: how a car lies in space, from the points of its four wheels (attitude.h has the arithmetic). The record fields it
// reads and writes are named in docs/behaviour/car-fields.tsv.
#include <cstddef>

#include "sim/attitude.h"
#include "sim/car_record.h"

namespace kamata::sim {

// The sum of the four wheel points, normalised, is the car's slope; its pitch and the angle about z turn it to an axis, and the two matrices
// carry the velocity and the angular rate (the car's `localVelocity` and `angularRate`) into the car's frame.
template <class Table>
void stepCarAttitude(Car& car, Table table) {
  CarAttitudeInputs in{};
  for (std::size_t i = 0; i < car.wheels.size(); ++i) in.wheelPoints[i] = car.wheels[i].point;
  in.frame = car.frameRotation;
  in.firstAxis = car.localVelocity;
  in.secondAxis = car.angularRate;
  const CarAttitude out = carAttitude(in, table);
  car.slope = out.up;
  car.pitch = out.pitch;
  car.angleAboutZ = out.angleAboutZ;
  car.toCar = out.toCar;
  car.fromCar = out.fromCar;
  car.localVelocityInCar = out.turnedFirst;
  car.angularRateInCar = out.turnedSecond;
}

}  // namespace kamata::sim
