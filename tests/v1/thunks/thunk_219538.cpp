#include "car_build_record.h"

namespace kamata::v1 {

// The outer car build: the whole car block (0xEE0 bytes) is cleared by the library's memset, then 0x219588 builds the geometry; a0 the car, a1 its number,
// a2 the model block. (The clear covers the words no map has: the record starts from zero.)
void thunk_219538(Call& call) {
  const std::uint32_t car = call.argument(0), index = call.argument(1), model = call.argument(2);
  call.setArgument(0, car);
  call.setArgument(1, 0);
  call.setArgument(2, kCarBlockBytes);
  call.call(0x2D5DB0);
  car_build::buildGeometryOnGuest(call, car, index, model);
}

}  // namespace kamata::v1
