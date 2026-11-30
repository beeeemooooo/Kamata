#pragma once
// The step of a car's body (0x203560) over the records: the angles and the position move by the car's rates, rounded to thousandths, the
// frames and the up vector are made, and the functions that follow (the orientation step, the wheels meeting the ground, the attitude, the
// change of segment, the wheel angles and the steering tuning) are called in the original's order. The arithmetic is in car_motion.h.

#include "core/atan_table.h"
#include "sim/car_motion.h"
#include "sim/car_record.h"
#include "sim/constants/body.h"
#include "sim/world.h"

namespace kamata::sim {

// `callees` is the functions of the tree the body step calls, in the order it calls them, each on the car this stage holds:
//   orientationStep(change)   0x207570 on the car's angles (in and out) and the rounded change of angle this stage hands it
//   wheelsOnGround()    0x2086A0        attitude()      0x203398        segmentChange()   0x20C358
//   wheelAngles()       0x2078C8        steeringTuning()  0x20A0B8, the last (a jump: the original ends in it)
// `sim::step` passes the stages; a test or the V1 thunk passes adapters that flush the records, run the original's function and reload them
// (behaviour/simstate.md 7.3). The records are not copied across a call: this stage reads them again after it. The original hands the change to
// 0x207570 through its work record (at +0xB0), which the thunk's adapter fills; no other word of that record passes between these functions.
template <class Table, class Callees>
void stepCarBody(Car& car, const BodyStepConstants& setup, const World& world, Table table, Callees& callees) {
  car.anglesBefore = car.angles;
  const core::Vec4 pulled = pulledChange(core::scale(car.angularRate, world.timeStep), car.rateBias, setup.ranges);
  callees.orientationStep(quantized(pulled, setup.factor));
  car.angles.x = heldInRange(car.angles.x, setup.anglesLow, setup.anglesHigh);
  car.angles.z = heldInRange(car.angles.z, setup.anglesLow, setup.anglesHigh);
  car.positionBefore = car.carPosition;
  const core::Vec4 move = quantized(core::scale(car.velocity, world.timeStep), setup.factor);
  const BodyMove moved = movedBody(world.gameMode, car.carPosition, car.velocity.x, car.velocity.z, move);
  car.carPosition = moved.position;
  car.velocity.x = moved.velocityX;
  car.velocity.z = moved.velocityZ;
  car.headingBefore = car.heading;
  car.heading = core::atan2FromTable(car.velocity.z, car.velocity.x, table);
  const BodyFrames frames = bodyFrames(car.angles, car.carPosition);
  car.carMatrix = frames.withPosition;
  car.frameRotation = frames.rotationOnly;
  const BodyUp up = bodyUp(frames.rotationOnly, {0.0f, 1.0f, 0.0f, 0.0f}, setup.forwardScale);
  car.direction = up.forward;
  car.upCopy = up.up;
  callees.wheelsOnGround();
  callees.attitude();
  callees.segmentChange();
  const BodySpeeds speeds = bodySpeeds(car.velocity.x, car.velocity.y, car.velocity.z, car.localVelocity.z, setup.speedDivisor);
  car.speed = speeds.total;
  car.speedPerHour = speeds.perHour;
  car.spinStep = speeds.carValueRatio;
  car.wheelSpeed = speeds.totalRatio;
  callees.wheelAngles();
  callees.steeringTuning();
}

}  // namespace kamata::sim
