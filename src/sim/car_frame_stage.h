#pragma once
// 0x2020B8 over the car record: the frames of a car from the slope under it, the lift of a wheel that sank, which wheels touch, and then the car's place
// along the course (car_frame.h and wheel.h have the arithmetic; 0x20BFB0 is track_stage.h and is called directly, simstate 7.3.3). The fields are named in
// docs/behaviour/car-fields.tsv: the slope is the car's `slope` (a height and the two horizontal numbers in x, y and z), the two frames are `toSlope` and
// `fromSlope`, the wheels' heights their `suspension.travelLimit` and their contact words `atLimit`.
#include <cstdint>
#include <optional>

#include "sim/car_frame.h"
#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/track_stage.h"
#include "sim/wheel.h"

namespace kamata::sim {

// `spinModeOf(ref)` is the mode word at +4 of the record the car's `spec` names (the wheel spin record, which steering_angle.h reads), `table`
// the arctangent table, `startOf` and `recordOf` the course's segments (track_stage.h). False when the ring the key laps in is not positive (the original
// takes break 7 in the key, after the stores of this function).
template <class Table, class SpinModeOf, class StartOf, class RecordOf>
bool stepCarFrames(Car& car, const CarBody& body, const TrackConstants& constants, const World& world, Table table, SpinModeOf spinModeOf, StartOf startOf, RecordOf recordOf) {
  const SlopeAngles angles = slopeAngles(car.slope.x, car.slope.y, car.slope.z, table);
  const core::XZFrames frames = slopeFrames(angles);
  car.toSlope = frames.to;
  car.fromSlope = frames.from;
  LiftInputs lift{.angles = angles,
                  .toSlope = frames.to,
                  .carAngle = car.angles.y,
                  .wheelHeights = {},
                  .up = car.groundNormalInCar,
                  .position = car.carPosition,
                  .velocity = car.velocity};
  for (std::size_t wheel = 0; wheel < lift.wheelHeights.size(); ++wheel) lift.wheelHeights[wheel] = car.wheels[wheel].suspension.travelLimit;
  if (const std::optional<LiftedCar> lifted = liftCar(lift)) {
    car.carPosition = lifted->position;
    car.velocity = lifted->velocity;
  }
  const WheelContacts contacts = wheelContacts(
      {car.wheels[0].atLimit != 0, car.wheels[1].atLimit != 0, car.wheels[2].atLimit != 0, car.wheels[3].atLimit != 0}, static_cast<int>(spinModeOf(body.spec)));
  car.driven = contacts.driven ? 1u : 0u;
  car.excursionFlag = contacts.secondPair ? std::uint16_t{1} : std::uint16_t{0};
  car.motor = contacts.firstPair ? std::uint16_t{1} : std::uint16_t{0};
  return stepCarTrack(car, constants, world, startOf, recordOf);
}

}  // namespace kamata::sim
