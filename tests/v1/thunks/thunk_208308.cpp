#include "atan_table_record.h"
#include "car_io.h"
#include "road_map.h"
#include "search_map.h"
#include "sim/ground_stage.h"
#include "wheel_fields.h"

namespace kamata::v1 {

// sim::placeWheelOnCourse for the wheel record in a1 of the car in a0 (the field maps: car_map.h, wheel_map.h). The course look-up is 0x20AD90 on the road
// and search records at +0x280 of the work record (road_map.h, search_map.h): the thunk puts the query's point, direction and segment in them and reads the
// course's position and the contact from them, run through the registry between a flush and a reload (simstate.md 7.3).
void thunk_208308(Call& call) {
  const std::uint32_t car = call.argument(0), record = call.argument(1);
  const std::uint32_t first = car + wheel::kFirstWheelInCar;
  if (record < first || (record - first) % wheel::kWheelStride != 0 || (record - first) / wheel::kWheelStride >= sim::kWheelCount) {
    call.trap("the wheel record is not one of the car's wheels");
    return;
  }
  const std::size_t index = (record - first) / wheel::kWheelStride;
  CarInFlight f(call, car);
  const std::uint32_t view = globals::scratchAddress(call) + search::kInView;
  sim::placeWheelOnCourse(f.car(), f.body(), index, atanTable(call), [&](const sim::CourseQuery& query) {
    f.flush();
    RoadLookupInFlight road(call, view);
    SearchInFlight search(call, view);
    search.record().point = query.position;
    search.record().segment = static_cast<std::int32_t>(query.segment);
    road.record().direction = query.direction;
    search.flush();
    road.flush();
    call.setArgument(0, view);
    call.call(0x20AD90);
    const float height = call.floatRegister(0);
    f.reload();
    RoadLookupInFlight found(call, view);
    return sim::CourseHit{height, found.record().surfaceNormal, found.record().surface};
  });
  f.flush();
}

}  // namespace kamata::v1
