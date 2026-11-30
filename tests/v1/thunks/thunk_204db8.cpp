#include "pulse_record.h"

namespace kamata::v1 {

// sim::setUpCarPulse on the car in a0 with the kind in a1 (the field map: car_map.h; the lane table: driver_globals.h; 0x205798 and 0x205AF0 call the stage from their own stages, 0x205D38 through particle_env.h and pulse_record.h). The generated function
// also holds the code from 0x204EA0 on (39 instructions): nothing calls it and the registry has no entry for it, so it is dead code and not
// ported.
void thunk_204db8(Call& call) { setUpPulseOnCar(call, call.argument(0), static_cast<std::int32_t>(call.argument(1))); }

}  // namespace kamata::v1
