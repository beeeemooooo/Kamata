#pragma once
// 0x205348 over the car record: where a computer-driven car aims across the track to pass the cars in its way (gap_pick.h has the arithmetic).
// The fields it reads are named in docs/behaviour/car-fields.tsv.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "sim/car_record.h"
#include "sim/gap_pick.h"
#include "sim/lane.h"

namespace kamata::sim {

// The aim across the track, none when there is none. The car keeps two lateral positions of the cars in its way: more is outside the precondition
// (the caller checks `carsInWay`; the guard here is ours, for the span, and the original has none). `laneCenter(node)` is the centre of the lane of the car's node and `roomAt(node)` the room of the node.
template <class LaneCenter, class RoomAt>
std::optional<float> pickCarGap(const Car& car, LaneCenter laneCenter, RoomAt roomAt) {
  const std::size_t count = car.carsInWay;
  if (count == 0) return std::nullopt;  // the lane and the node are not looked at when no car is in the way
  if (count > kMaxCarsInWay) return std::nullopt;
  const std::array<float, kMaxCarsInWay> cars{car.inWayFirst, car.inWaySecond};
  const std::int32_t node = static_cast<std::int32_t>(car.node);
  const NodeRoom room = roomAt(node);
  const GapPick pick = pickGap(std::span<const float>(cars.data(), count), car.roomLower, car.roomUpper, laneCenter(node), room.negative, room.positive);
  if (!pick.found) return std::nullopt;
  return pick.aim;
}

}  // namespace kamata::sim
