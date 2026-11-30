#include "aim_course.h"
#include "atan_table_record.h"
#include "car_io.h"
#include "driver_globals.h"
#include "world_reader.h"

namespace kamata::v1 {

// sim::stepCarFollowAim on the car in a0 (the field map: car_map.h; the course: aim_course.h; the time step, the wrap constants and the rate divisors:
// driver_globals.h): the aim of 0x204728 (the stage's own call) and the tracked angle that follows it. A course of no nodes ends it with a trap before
// anything is stored.
void thunk_207060(Call& call) {
  CarInFlight f(call, call.argument(0));
  if (!sim::stepCarFollowAim(f.car(), globals::followAimConstants(call), globals::gameWorld(call), GuestCourse(call), atanTable(call))) {
    call.trap("break 7: the course has no nodes");
    return;
  }
  f.flush();
}

}  // namespace kamata::v1
