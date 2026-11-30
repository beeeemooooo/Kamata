#pragma once
// 0x20BFB0 over the car record: where the car is along and across its segment of the course (segment.h has the arithmetic) and the key that
// follows from it, with the rate the key changes at. The fields are named in docs/behaviour/car-fields.tsv.
#include <cstdint>

#include "sim/car_record.h"
#include "sim/constants/course.h"
#include "sim/segment.h"
#include "sim/world.h"

namespace kamata::sim {

// `startOf(segment)` is the segment's start vector and `recordOf(segment)` its record. The world's ring is the one the key laps in. False, with the car as it
// was, when the ring is not positive (the original traps on zero).
template <class StartOf, class RecordOf>
bool stepCarTrack(Car& car, const TrackConstants& constants, const World& world, StartOf startOf, RecordOf recordOf) {
  if (world.ring <= 0) return false;
  const std::int32_t segment = static_cast<std::int32_t>(car.node);
  core::Vec4 start = startOf(segment);
  start.w = 0.0f;  // this function builds the start with a zero fourth lane
  const SegmentCoordinates c = segmentCoordinates(start, car.carPosition, recordOf(segment), world.isReverse());
  car.along = c.local.x;
  car.lateral = c.local.z;
  car.carFraction = c.fraction;
  car.alongFromStart = c.alongFromStart;
  const std::int32_t previous = static_cast<std::int32_t>(car.trackKey);
  const TrackKey key = advanceTrackKey({static_cast<std::int32_t>(car.segmentKey), c.alongFromStart, previous, world.ring,
                                        static_cast<KeyWrap>(car.keyWrap), constants.rateScale, world.timeStep});
  car.lastTrackKey = static_cast<std::uint32_t>(previous);
  car.trackKey = static_cast<std::uint32_t>(key.key);
  car.keyByRing = static_cast<std::uint32_t>(key.wrapped);
  car.keyRate = key.rate;
  car.acrossOverWidth = c.acrossOverWidth;
  car.roomLeft = c.roomLeft;
  car.laneFraction = c.laneFraction;
  return true;
}

}  // namespace kamata::sim
