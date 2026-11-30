#include "aim_course.h"
#include "atan_table_record.h"
#include "car_io.h"
#include "driver_globals.h"
#include "world_reader.h"

namespace kamata::v1 {

// sim::aimAheadAngle for the car in a0 (the field map: car_map.h; the course: aim_course.h; the game's words: driver_globals.h); the angle is returned in
// f0. The original traps on a ring of no nodes (break 7) and so does the thunk; the sine and cosine are the ported ones, so a course angle past their range
// traps too.
void thunk_204728(Call& call) {
  CarInFlight f(call, call.argument(0));
  const std::optional<float> angle = sim::aimAheadAngle(f.car(), globals::aimConstants(call), globals::gameWorld(call), GuestCourse(call), atanTable(call));
  if (!angle) {
    call.trap("break 7: the course has no nodes");
    return;
  }
  call.setFloatRegister(0, *angle);
}

}  // namespace kamata::v1
