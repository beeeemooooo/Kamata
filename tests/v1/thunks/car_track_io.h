#pragma once
// The car's place along the course (0x20BFB0), shared by its thunk and the thunks of the functions that end in it: sim::stepCarTrack on the car
// through its field map (car_map.h). The segment's start is the vector at the table gp - 0x591C, its record the 0x28
// bytes at gp - 0x5920 (segment_record.h); the globals are course_globals.h's (the ring the key laps in, which the original traps on when it is
// zero and the thunk on zero or under; the rate's scale and the length of a tick).
#include "car_io.h"
#include "course_globals.h"
#include "segment_record.h"
#include "sim/track_stage.h"
#include "world_reader.h"

namespace kamata::v1 {

inline void advanceCarTrack(Call& call, std::uint32_t carAddress) {
  CarInFlight car(call, carAddress);
  const bool done = sim::stepCarTrack(
      car.car(), globals::trackConstants(call), globals::gameWorld(call),
      [&](std::int32_t segment) { return segmentStart(call, static_cast<std::uint32_t>(segment)); },
      [&](std::int32_t segment) { return readSegmentRecord(call, static_cast<std::uint32_t>(segment)); });
  if (!done) call.trap("the key by a ring of no nodes");
  car.flush();
}

}  // namespace kamata::v1
