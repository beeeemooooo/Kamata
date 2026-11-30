#include "aim_course.h"
#include "atan_table_record.h"
#include "car_io.h"
#include "driver_globals.h"

namespace kamata::v1 {

// The angle from the car in a0 to the point on the course a1 nodes from its node (sim::aimAtCarNode, aim_stage.h), returned in f0. The height of the
// point is the ground's: 0x20ACE8, through the registry, with the point in a frame of the thunk's own (aim_course.h). The original traps on a ring of no
// nodes (break 7); the sine and cosine are the ported ones, so a course angle past their range traps too.
void thunk_211060(Call& call) {
  CarInFlight f(call, call.argument(0));
  const std::optional<float> angle = sim::aimAtCarNode(
      f.car(), static_cast<std::int32_t>(call.argument(1)), globals::nodeCount(call), GuestCourse(call), atanTable(call),
      [&](const core::Vec4& probe) { return groundHeightBelow(call, probe, [&] { f.flush(); }, [&] { f.reload(); }); });
  if (!angle) {
    call.trap("break 7: the course has no nodes");
    return;
  }
  call.setFloatRegister(0, *angle);
}

}  // namespace kamata::v1
