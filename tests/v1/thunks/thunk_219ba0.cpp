#include "car_body_map.h"
#include "car_build_record.h"
#include "sim/car_body.h"

namespace kamata::v1 {

// A player's car keeps the ref of its specification (sim::keepPlayerSpec, a word of the car's body): a0 the car, a1 the specification.
void thunk_219ba0(Call& call) {
  const std::uint32_t car = call.argument(0);
  const sim::CarBody before = readRecord<sim::CarBody>(call, car, kCarBodyMap);
  sim::CarBody after = before;
  sim::keepPlayerSpec(after, call.argument(1));
  writeChanges(call, car, before, after, kCarBodyMap);
}

}  // namespace kamata::v1
