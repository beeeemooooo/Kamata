#include "car_track_io.h"

namespace kamata::v1 {

// sim::stepCarTrack for the car in a0 (car_track_io.h).
void thunk_20bfb0(Call& call) { advanceCarTrack(call, call.argument(0)); }

}  // namespace kamata::v1
