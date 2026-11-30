#include "frame_course.h"
#include "frame_map.h"
#include "segment_record.h"
#include "sim/quad_frame_stage.h"

namespace kamata::v1 {

// sim::stepQuadFrame for the frame record in a0 (frame_map.h) and the two tables of corners in a1 and a2: a corner is three halfwords of the entry 8 bytes
// apart from +0x10 of the table, the entries of each table named by the record's two corner indices ([0x38] and [0x3C]) and the next. The scale is the game's
// (gp - 0x7B40, frame_course.h).
void thunk_20b270(Call& call) {
  FrameInFlight frame(call, call.argument(0));
  const std::uint32_t tables[2] = {call.argument(1), call.argument(2)};
  const std::uint32_t indices[2] = {static_cast<std::uint32_t>(frame.record().cornerFirst), static_cast<std::uint32_t>(frame.record().cornerSecond)};
  sim::QuadCorners corners{};
  for (std::uint32_t corner = 0; corner < 4; ++corner) {
    const std::uint32_t entry = nodeEntryAddress(tables[corner / 2], indices[corner / 2] + corner % 2);
    corners[corner] = readEdgeOffset(call, entry);
  }
  (void)sim::stepQuadFrame(frame.record(), corners, frameWorld(call).quadScale);
  frame.flush();
}

}  // namespace kamata::v1
