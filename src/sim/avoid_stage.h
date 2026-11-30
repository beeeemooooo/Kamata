#pragma once
// 0x205798 over the car record: the room a computer-driven car has across the track once the cars beside it are counted (avoid.h has the
// arithmetic), and the pulse that follows when it must re-aim. The fields it reads and writes are named in docs/behaviour/car-fields.tsv.
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

#include "sim/avoid.h"
#include "sim/car_extent.h"
#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/constants/driver.h"
#include "sim/course.h"
#include "sim/lane.h"
#include "sim/neighbours.h"
#include "sim/pulse_stage.h"

namespace kamata::sim {

// What the avoidance reads of another car: how far its footprint reaches along the track each way (the inputs of extentGap) and its lateral position.
// The pair is `CarExtent` of approach.h (group C) plus the lateral position; the two merge when 0x204F90 is converted (the debt register).
struct NeighbourCar {
  float forward, backward, lateral;
};

namespace avoid_stage_detail {

inline constexpr std::size_t kListed = static_cast<std::size_t>(kNeighbourSlots);  // the cars each list of the car keeps
static_assert(std::extent_v<decltype(Car::carsAhead)> == kListed && std::extent_v<decltype(Car::carsBehind)> == kListed);

// The cars of one list up to the first null pointer, each with its gap along the track from the car's own reach (`forward`, `backward`), the gap the
// list holds for it and its lateral position.
template <class NeighbourAt>
std::size_t listNeighbours(std::span<const std::uint32_t, kListed> cars, std::span<const std::int32_t, kListed> gaps, float forward, float backward,
                           bool alternate, NeighbourAt neighbourAt, std::array<Neighbour, kListed>& out) {
  std::size_t count = 0;
  while (count < kListed && cars[count] != 0) {
    const NeighbourCar other = neighbourAt(cars[count]);
    out[count] = {extentGap(forward, backward, other.forward, other.backward, alternate), gaps[count], other.lateral};
    ++count;
  }
  return count;
}

}  // namespace avoid_stage_detail

// `laneAt(node)` is the lane table's entry, `roomAt(node)` the course node's room and `neighbourAt(pointer)` the car a list entry points at. The room is
// stored; when the lane centre is outside it the pulse is aimed at the car's own place (the second target), and when only the car is outside it the
// pulse returns toward the lane (pulse_stage.h). The stage stores no member of another car, and none of those it reads of one (the footprint's reach, the
// lateral position) is a member it stores in this car, so a list that names the car itself reads what the copy holds (simstate 7.5).
template <class LaneAt, class RoomAt, class NeighbourAt>
void stepCarAvoid(Car& car, const CarBody& body, const AvoidGlobals& globals, float dt, LaneAt laneAt, RoomAt roomAt, NeighbourAt neighbourAt) {
  using namespace avoid_stage_detail;
  const std::int32_t node = static_cast<std::int32_t>(car.node);
  const NodeRoom room = roomAt(node);
  const LaneEntry lane = laneAt(node);
  const CarExtent own = extentOf(body);
  const float forward = own.forward, backward = own.backward;
  std::array<Neighbour, kListed> first{}, second{};
  const std::size_t firstCount = listNeighbours(car.carsAhead, car.aheadGaps, forward, backward, false, neighbourAt, first);
  const std::size_t secondCount = listNeighbours(car.carsBehind, car.behindGaps, forward, backward, true, neighbourAt, second);
  const AvoidInputs in{room.negative, room.positive, car.lateral, lane.center, globals.firstScale, globals.secondScale};
  const AvoidResult out = avoid(in, std::span<const Neighbour>(first.data(), firstCount), std::span<const Neighbour>(second.data(), secondCount));
  car.roomLower = out.lowerBound;
  car.roomUpper = out.upperBound;
  if (out.action == AvoidAction::HoldPosition) {
    car.pulseSecondTarget = out.holdTarget;
    setUpCarPulse(car, 1, dt, laneAt);
  } else if (out.action == AvoidAction::ReturnToCentre) {
    setUpCarPulse(car, 0, dt, laneAt);
  }
}

}  // namespace kamata::sim
