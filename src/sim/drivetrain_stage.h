#pragma once
// 0x206EC0 over the car record and the engine data it points at: the engine and pad side of a car for one tick. It runs the over-rev countdown
// (0x211500), the engine (0x2133E8), the gearbox (0x212F38), the throttle ramp (0x211178) and the brake and its force (0x211268), each a converted stage over
// the same car and called directly (simstate 7.3.3), the three that take the car's pad word reading its low half; then, when the wheels are driven, the
// clutch's torque joins the engine's output (clutch_load.h has the arithmetic) and the launch assist runs down, the car's `ratio` takes a constant of the game,
// and the brake ramp starts at one under the conditions of clutch_load.h `levelStartsAtOne`. The fields are named in docs/behaviour/car-fields.tsv.
#include <cstdint>

#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/clutch_load.h"
#include "sim/constants/drivetrain.h"
#include "sim/engine_data.h"
#include "sim/engine_stage.h"
#include "sim/gearbox_stage.h"
#include "sim/pedal_stage.h"
#include "sim/world.h"

namespace kamata::sim {

// The two numbers of the tuning record the car's `launchTuning` word names: the limit and the share.
struct LaunchTuning {
  float limit, share;
};

// `launchTuningOf(ref)` reads the tuning record, only while the assist runs. A gear outside the engine data's tables (the engine's or the gearbox's) is
// reported and the step ends there, with what the stages before it stored stored (their callees read the words after the table in the original).
template <class LaunchTuningOf>
GearTableRead stepCarDrivetrain(Car& car, const CarBody& body, const EngineData& data, const DrivetrainConstants& constants, const World& world, LaunchTuningOf launchTuningOf) {
  const auto padWord = [&car] { return static_cast<std::uint16_t>(car.padWord); };
  stepCarOverRev(car, data, world);
  if (stepCarEngine(car, data, constants.engine, world) == GearTableRead::GearOutsideTables) return GearTableRead::GearOutsideTables;
  if (stepCarGearbox(car, body, data, constants.gearbox, world, shiftButtonsOf(body, padWord)) == GearTableRead::GearOutsideTables) return GearTableRead::GearOutsideTables;
  stepCarThrottle(car, padWord(), constants.throttle, world);
  stepCarBrakeForce(car, data, padWord(), constants.brake, world);
  ClutchLoadInputs in{};
  in.driven = car.driven != 0;
  in.torque = car.sideForce.z;
  in.clutchTorque = car.clutchTorque;
  in.remaining = car.launchRemaining;
  if (in.driven && launchAssistActive(in.remaining)) {  // the tuning record is only read while the assist runs
    const LaunchTuning tuning = launchTuningOf(body.launchTuning);
    in.limit = tuning.limit;
    in.share = tuning.share;
    in.straightScale = constants.launch.straightScale;
    in.straightDivisor = constants.launch.straightDivisor;
    in.squaredScale = constants.launch.squaredScale;
    in.squaredDivisor = constants.launch.squaredDivisor;
    in.timeStep = world.timeStep;
  }
  const ClutchLoad out = clutchLoad(in);
  if (out.driven) car.sideForce.z = out.torque;
  if (out.assisted) car.launchRemaining = out.remaining;
  car.ratio = constants.launch.ratio;
  if (levelStartsAtOne(car.brakeRamp, world.gameMode, car.load)) car.brakeRamp = kLevelStarted;
  return GearTableRead::Done;
}

}  // namespace kamata::sim
