#include "road_map.h"
#include "segment_record.h"
#include "sim/road_under_stage.h"

namespace kamata::v1 {

// sim::stepSegmentRoom on the room record in a0 (road_map.h): [0x80] the segment and [0x70] the point in, the rest written. segment_record.h
// has the course's tables (the segment's start is the vector at the table gp - 0x591C, its record the 0x28 bytes at gp - 0x5920).
void thunk_20bdc8(Call& call) {
  RoomInFlight room(call, call.argument(0));
  sim::stepSegmentRoom(
      room.record(), courseRunsReverse(call),
      [&](std::int32_t segment) { return segmentStart(call, static_cast<std::uint32_t>(segment)); },
      [&](std::int32_t segment) { return readSegmentRecord(call, static_cast<std::uint32_t>(segment)); });
  room.flush();
}

}  // namespace kamata::v1
