#include "car_io.h"
#include "engine_data_map.h"
#include "sim/engine_data.h"

namespace kamata::v1 {

// sim::torqueCurveAt (engine_data.h) on the car in a0 (the field map: car_map.h) and the engine data its `engineData` word points at (engine_data_map.h), at the
// revs in f12. The result is returned in f0. Nothing is stored.
void thunk_213338(Call& call) {
  CarInFlight f(call, call.argument(0));
  const sim::EngineData data = readEngineData(call, call.argument(0), f.body());
  call.setFloatRegister(0, sim::torqueCurveAt(data, call.floatRegister(12), f.car().revs));
}

}  // namespace kamata::v1
