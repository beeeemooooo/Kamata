#include "atan_table_record.h"
#include "car_io.h"
#include "course_globals.h"
#include "sim/car_frame_stage.h"
#include "world_reader.h"

namespace kamata::v1 {

// sim::stepCarFrames on the car in a0 (the field map: car_map.h): the frames from the slope under it, the lift of a wheel that sank, the wheels'
// contact flags and the driven flag, then the car's place along the course (0x20BFB0, the stage's own call: the segments are segment_record.h and the
// ring and the rate's scale course_globals.h). The wheel spin record the car's `spec` word names has the mode at +4. The original takes break 7
// in the key when the ring is zero, after the stores before it; the thunk stores them and traps.
void thunk_2020b8(Call& call) {
  CarInFlight f(call, call.argument(0));
  const bool done = sim::stepCarFrames(
      f.car(), f.body(), globals::trackConstants(call), globals::gameWorld(call), atanTable(call), [&](std::uint32_t record) { return call.readS32(record + 4); },
      [&](std::int32_t segment) { return segmentStart(call, static_cast<std::uint32_t>(segment)); },
      [&](std::int32_t segment) { return readSegmentRecord(call, static_cast<std::uint32_t>(segment)); });
  f.flush();
  if (!done) call.trap("the key by a ring of no nodes");
}

}  // namespace kamata::v1
