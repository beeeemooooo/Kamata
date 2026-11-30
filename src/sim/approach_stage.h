#pragma once
// 0x204F90 over the car record: how soon the cars listed beside a car would reach it, and which two are the soonest (approach.h has the
// arithmetic). The fields are named in docs/behaviour/car-fields.tsv.
#include <cstddef>
#include <cstdint>

#include "sim/approach.h"
#include "sim/car_extent.h"
#include "sim/world.h"
#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/constants/driver.h"

namespace kamata::sim {

// What the stage reads of a listed car (a car of the race, by the reference the list holds; the other cars are not in flight).
struct ListedCarView {
  CarExtent extent;
  core::Vec4 position, lastPosition;
  bool hasFlag;
  float lateral;
};

// What the stage did: nothing (the car already keeps more soonest values than two, and the original's sort would read past them), or it ran with a
// list that was empty or not (what the original returns).
enum class ApproachOutcome { Trapped, NoCars, HadCars };

// `viewOf(reference)` reads a listed car. A listed car may be the car itself: everything is read from the listed cars before the stage stores, and
// what it reads of them (positions, the flag, the lateral position, the extents) is disjoint from what it stores.
template <class ViewOf>
ApproachOutcome stepCarApproach(Car& car, const CarBody& body, const ApproachConstants& constants, const World& world, ViewOf viewOf) {
  static_assert(sizeof(car.carsAhead) / sizeof(car.carsAhead[0]) == kMaxListedCars && sizeof(car.aheadGaps) / sizeof(car.aheadGaps[0]) == kMaxListedCars);
  ApproachInputs in{};
  in.leadStart = constants.leadStart;
  in.extent = extentOf(body);
  in.position = car.carPosition;
  in.lastPosition = car.positionBefore;
  for (std::size_t i = 0; i < kMaxListedCars; ++i) {
    if (car.carsAhead[i] == 0) break;
    const ListedCarView view = viewOf(car.carsAhead[i]);
    in.cars[i] = {view.extent, car.aheadGaps[i], view.position, view.lastPosition, view.hasFlag, view.lateral};
    ++in.listed;
  }
  in.weightScale = constants.weightScale;
  in.timeStep = world.timeStep;
  in.speed = car.speed;
  in.speedScale = constants.speedScale;
  in.soonestStart = constants.soonestStart;
  in.count = static_cast<std::int32_t>(car.carsInWay);
  in.values = {car.inWayFirst, car.inWaySecond};
  if (in.listed > 0 && in.count > kMaxSoonest) return ApproachOutcome::Trapped;
  const Approach out = approachCars(in);
  car.closing = out.lead;
  if (out.hadCars) {
    car.inWayFirst = out.values[0];
    car.inWaySecond = out.values[1];
    car.carsInWay = static_cast<std::uint32_t>(out.count);
  }
  return out.hadCars ? ApproachOutcome::HadCars : ApproachOutcome::NoCars;
}

}  // namespace kamata::sim
