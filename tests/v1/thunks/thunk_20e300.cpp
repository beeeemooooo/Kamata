#include "course_globals.h"
#include "road_map.h"
#include "search_map.h"
#include "segment_record.h"
#include "sim/road_under_stage.h"

namespace kamata::v1 {

namespace {

// 0x20BDC8 on the room record inside the road record (the callee: the road record is stored before it and read after it, simstate.md 7.3).
class RoomCallee {
 public:
  RoomCallee(Call& call, RoadLookupInFlight& road) : call_(call), road_(road) {}
  void operator()() {
    road_.flush();
    call_.setArgument(0, road_.address() + road::kRoomInRoad);
    call_.call(0x20BDC8);
    road_.reload();
  }

 private:
  Call& call_;
  RoadLookupInFlight& road_;
};

}  // namespace

// sim::stepRoadUnder on the road record in a0 (road_map.h; the lane of the segment the record's car is in and the road under it, road_lane.h):
// [0x00] the view matrix, [0xB0] the segment and [0x90] the position in; the lane's points, its normals, the surface kind and the nodes' addresses
// written, the height of the road under the car returned in f0. For the third lane the room record at +0x230 is asked of 0x20BDC8 and its [0x2C4]
// (how far across the road the car is) blends the normals. The globals are course_globals.h's (the ring size, which the
// original traps on when it is zero, the nodes, the scale of the lane points' offsets and the threshold). The original also writes, before they are written over, the cross
// product of the start side line to [0x1D0] and the quad's diagonals and the blend's vectors to [0x1A0] and [0x1B0]: no function reads them in
// between, so they are not written here.
void thunk_20e300(Call& call) {
  const std::int32_t count = globals::nodeCount(call);
  if (count == 0) {
    call.trap("break 7: the course has no nodes");  // the original stored the segment copy at +0x1F8 first; nothing is stored here
    return;
  }
  RoadLookupInFlight road(call, call.argument(0));
  SearchInFlight search(call, call.argument(0));  // the point and the node addresses are the search record's; the two maps share no byte
  RoomCallee askRoom(call, road);
  const float height = sim::stepRoadUnder(
      road.record(), search.record(), globals::roadConstants(call), count, [&](std::int32_t segment) { return segmentStartAddress(call, static_cast<std::uint32_t>(segment)); },
      [&](std::int32_t segment) { return readRoadNode(call, segmentStartAddress(call, static_cast<std::uint32_t>(segment))); }, askRoom);
  road.flush();
  search.flush();
  call.setFloatRegister(0, height);
}

}  // namespace kamata::v1
