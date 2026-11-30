#include "atan_table_record.h"
#include "frame_course.h"
#include "frame_map.h"
#include "search_io.h"

namespace kamata::v1 {

// sim::stepSegmentFrame for the frame record in a0 (frame_map.h): [0x00] the position, [0x28] the segment to search from, [0x2C] a value whose sign says which
// way round the frame is made (negative: forwards), in; [0x30] and [0x34] the segment found and the next, [0x38] and [0x3C] the marked corner of each end
// point of the segment (kept from the last time when nothing is marked), [0x80] and [0x90] the start points of those two segments (x, y, z), the quad of
// 0x20B270 at [0x40] to [0x70] with the widening at [0xA0], [0xB0] (forwards) or [0xC0] (backwards) the new normal with the horizontal length in its fourth
// lane, [0xD0] and [0xE0] the edges, [0xF0] to [0xF8] the integers of the quad's last corner, [0x110] the view matrix, [0x100] the first point through it and
// [0x20] (forwards) or [0x24] the z of that (assumed the distance along the normal) out. The search runs on the search record at +0xB50 of the work record the
// global at gp - 0x5928 points at (the position and the segment are copied into it first, as for 0x20C358). A point in no segment, or a course without nodes,
// ends the original in a loop that never ends or a break: the thunk traps; what was stored before it stays stored.
void thunk_20b4f8(Call& call) {
  FrameInFlight frame(call, call.argument(0));
  const std::uint32_t work = globals::scratchAddress(call);
  SearchInFlight search(call, work + search::kInWorkRecord);
  if (rangesOverlap(frame.address(), frame::kBlockBytes, search.address(), search::kBlockBytes)) {
    call.trap("the frame record and the search record overlap: a stage would see two copies of the same bytes");
    return;
  }
  const GuestFrameCourse course(call);
  // The result is dropped on purpose: the search traps by itself when it finds no segment, and what was stored before it stays stored (7.4).
  (void)sim::stepSegmentFrame(frame.record(), search.record(), frameWorld(call), course, [&] { return runSegmentSearch(call, search.record()); },
                        atanTable(call));
  frame.flush();
  search.flush();
}

}  // namespace kamata::v1
