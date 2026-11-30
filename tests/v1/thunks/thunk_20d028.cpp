#include "car_io.h"
#include "contact_car_view.h"
#include "contact_globals.h"
#include "sim/contact_stage.h"

namespace kamata::v1 {

// sim::stepCarContacts on the car in a0 against the cars of the race's ring (the race record and the cars it names, read as the narrow views of
// contact_car_view.h as they are asked for: race_in_flight.h). The work record the original keeps at gp - 0x5928 is not kept: nothing reads it
// (uncompared_scratch.h). The ring is the list sorted by place at
// 0x01DC0B84 (the count is the race's, at 0x01DBFD14), walked back round from the place at 0x01DC0BBC. Globals: contact_globals.h (the margins and the slack, the thresholds of the corner
// tests of 0x20CA88, the edge sides). A trap leaves everything as it was. The generated function holds a second body at 0x20DE18 that nothing calls;
// it is not converted.
void thunk_20d028(Call& call) {
  const std::uint32_t carAddress = call.argument(0);
  ContactCarsInFlight race(call);
  if (!race.ok()) return;
  GuestBodies bodies(call);
  const sim::ContactOutcome outcome = sim::stepCarContacts(carAddress, race.race(), globals::contactConstants(call),
                                                           call.readS32(call.globalPointer() - globals::kKeyRingFromGp),
                                                           [&race](std::uint32_t ref) -> ContactCarView& { return race.carAt(ref); },
                                                           [&bodies](std::uint32_t ref) -> const sim::CarBody& { return bodies.at(ref); });
  switch (outcome) {
    case sim::ContactOutcome::Done: race.flush(); return;
    case sim::ContactOutcome::CountOutsideRace: call.trap("the race's count of cars is outside its arrays"); return;
    case sim::ContactOutcome::StartOutsideList: call.trap("the starting place is not in the list"); return;
    case sim::ContactOutcome::CarListedTwice: call.trap("a car is listed twice"); return;
    case sim::ContactOutcome::KeyRingIsZero: call.trap("break 7: the keys are wrapped by zero"); return;
    case sim::ContactOutcome::KeyRingNegative: call.trap("the ring of the keys is not positive"); return;
  }
}

}  // namespace kamata::v1
