#include "atan_table_record.h"
#include "car_io.h"
#include "driver_globals.h"

namespace kamata::v1 {

// sim::stepCarCorneringPush on the car in a0 (the field map: car_map.h): the
// push of the car's cornering. The car's tuning record is the one its `corneringTuning` word (+0xE50) names; the seven constants are gp - 0x7DF8 ..
// gp - 0x7DE0 (driver_globals.h). The original computes the cosine with the ported function, so a bearing past its range traps here.
void thunk_2023e0(Call& call) {
  CarInFlight f(call, call.argument(0));
  sim::stepCarCorneringPush(f.car(), f.body(), globals::corneringConstants(call), [&](std::uint32_t record) { return globals::corneringTuning(call, record); },
                            atanTable(call));
  f.flush();
}

}  // namespace kamata::v1
