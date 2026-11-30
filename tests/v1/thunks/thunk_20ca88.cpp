#include "car_io.h"
#include "contact_car_view.h"
#include "contact_globals.h"
#include "globals_fields.h"
#include "sim/contact_stage.h"

namespace kamata::v1 {

// sim::stepQuadOverlap on the cars in a0 and a1 (the narrow views of contact_car_view.h); the kind is returned in v0. The thresholds are contact_globals.h's.
// The words the test leaves in the work record from +0x550 are read by nothing outside the contact's passes and are not kept (uncompared_scratch.h). The two cars
// are read only and share no byte with each other (a clash traps).
void thunk_20ca88(Call& call) {
  const std::uint32_t firstAddress = call.argument(0), secondAddress = call.argument(1);
  if (rangesOverlap(firstAddress, kContactCarViewBlockBytes, secondAddress, kContactCarViewBlockBytes)) {
    call.trap("the two cars share a byte: a stage would see two copies of the same bytes");
    return;
  }
  ContactCarAt first(call, firstAddress), second(call, secondAddress);
  GuestBodies bodies(call);
  const sim::Overlap kind = sim::stepQuadOverlap(first.record(), bodies.at(firstAddress), second.record(), bodies.at(secondAddress), globals::overlapThresholds(call));
  call.setResult(static_cast<std::int32_t>(kind));
}

}  // namespace kamata::v1
