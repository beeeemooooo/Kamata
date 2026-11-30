#include "atan_table_record.h"
#include "car_io.h"
#include "frame_course.h"
#include "frame_map.h"
#include "search_io.h"
#include "sim/boundary_stage.h"

namespace kamata::v1 {

// sim::stepBoundaryContact for the car in a0 and the segment-frame record at +0x880 of the work record the global at gp - 0x5928 points at (the field maps:
// car_map.h, frame_map.h). The frame is made by 0x20B4F8 (sim::stepSegmentFrame on the frame record and the
// search record at +0xB50, called directly: 7.3.3, nothing crosses the registry). It writes those two records and nothing else, so the car
// needs no flush or reload around it, and the damping (global gp - 0x7B3C: the first component of the velocity is scaled by it) can be read once at entry where
// the original reads it after each frame. The car and the two records are disjoint, as 7.5 requires. The contact's own lanes from +0x9D0 are not kept.
void thunk_20b850(Call& call) {
  CarInFlight car(call, call.argument(0));
  const std::uint32_t work = globals::scratchAddress(call);
  FrameInFlight frame(call, work + frame::kInWorkRecord);
  SearchInFlight search(call, work + search::kInWorkRecord);
  if (rangesOverlap(call.argument(0), kCarBlockBytes, work + frame::kInWorkRecord, frame::kBlockBytes) ||
      rangesOverlap(call.argument(0), kCarBlockBytes, search.address(), search::kBlockBytes)) {
    call.trap("the car and the segment-frame records overlap: a stage would see two copies of the same bytes");
    return;
  }
  const GuestFrameCourse course(call);
  const sim::FrameWorld world = frameWorld(call);
  sim::stepBoundaryContact(car.car(), car.body(), frame.record(), globals::edgeDamping(call), atanTable(call), [&] {
    return sim::stepSegmentFrame(frame.record(), search.record(), world, course, [&] { return runSegmentSearch(call, search.record()); },
                                 atanTable(call));
  });
  car.flush();
  frame.flush();
  search.flush();
}

}  // namespace kamata::v1
