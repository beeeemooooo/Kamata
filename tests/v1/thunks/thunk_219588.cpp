#include "car_build_record.h"

namespace kamata::v1 {

// The car's geometry and wheels from the model block (sim::buildCarGeometry); a0 the car, a1 its number, a2 the model block. The original ends by calling
// the cache flush (a system call), which Kamata does not have.
void thunk_219588(Call& call) { car_build::buildGeometryOnGuest(call, call.argument(0), call.argument(1), call.argument(2)); }

}  // namespace kamata::v1
