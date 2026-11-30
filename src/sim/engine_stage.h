#pragma once
// 0x2133E8 (the engine and drivetrain of a car) and 0x211500 (its over-rev countdown, over_rev.h) over the car record and the engine data it points at (engine.h has the arithmetic, engine_data.h the
// torque curve 0x213338 that it reads; the fields are named in docs/behaviour/car-fields.tsv and fields-engine-data.md).
// The kernel keeps its flat inputs: they come from three places (the car, the engine data and the game's constants), so it is not folded into a
// sub-record (simstate.md 7.2).
#include <cstdint>

#include "sim/car_record.h"
#include "sim/engine.h"
#include "sim/engine_data.h"
#include "sim/over_rev.h"
#include "sim/world.h"

namespace kamata::sim {

// The engine and drivetrain of the car for one tick; nothing is stored when the car's gear is outside the tables.
inline GearTableRead stepCarEngine(Car& car, const EngineData& data, const EngineConstants& constants, const World& world) {
  if (!gearInTables(car.gear)) return GearTableRead::GearOutsideTables;
  EngineInputs in{};
  in.data = {.redline = data.redline, .idle = data.idle, .outputScale = data.outputScale, .inertia = data.inertia, .drag = data.drag, .drive = data.driveScale};
  in.constants = constants;
  in.dt = world.timeStep;
  in.gameMode = world.gameMode;
  in.driven = car.driven != 0;
  in.gearRatio = data.gearRatios[car.gear];
  in.revs = car.revs;
  in.torqueCurve = torqueCurveAt(data, car.revs, car.revs);
  in.clutch = car.clutch;
  in.engagement = car.engagement;
  in.boost = car.progressBoost;
  in.wheelSpeed = car.wheelSpeed;
  in.signal = car.speed;
  in.lateral = car.velocityBearing;
  in.angularSpeed = car.angularSpeed;
  const EngineResult out = updateEngine(in);
  car.revs = out.revs;
  car.outputRevs = out.outputRevs;
  car.angularSpeed = out.angularSpeed;
  car.angularAcceleration = out.angularAcceleration;
  car.torque = out.torque;
  car.torqueCurve = in.torqueCurve;
  car.braking = out.braking;
  car.driveTorque = out.driveTorque;
  car.wheelTorque = out.wheelTorque;
  car.clutchTorque = out.clutchTorque;
  car.drivenSpeed = out.drivenSpeed;
  car.slipRate = out.slipRate;
  return GearTableRead::Done;
}

// 0x211500: the countdown that starts when the revs rise above the first gear's shift revs minus 1000 (in game mode 2). Its ceiling is the engine data's
// shift revs of gear 0.
inline void stepCarOverRev(Car& car, const EngineData& data, const World& world) {
  const OverRevState out = updateOverRev({car.overRevRemaining, car.overRevTotal, car.progressBoost},
                                         {world.gameMode, car.revs, data.shiftRevs[0], world.timeStep, car.slipRate});
  car.overRevRemaining = out.remaining;
  car.overRevTotal = out.total;
  car.progressBoost = out.progress;
}

}  // namespace kamata::sim
